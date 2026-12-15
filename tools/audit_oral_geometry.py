#!/usr/bin/env python3
"""Read-only audit of exported oral anatomy meshes and their MHR attachment chains."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
from typing import Any

from validate_avatar_glb import load_gltf_document

# Canonical semantic object names required by docs/AVATAR_ORAL_ANATOMY.md.
REQUIRED_MESH_NODES = {
    "upper_teeth": "AM_Teeth_Upper",
    "lower_teeth": "AM_Teeth_Lower",
    "upper_gums": "AM_Gums_Upper",
    "lower_gums": "AM_Gums_Lower",
    "tongue": "AM_Tongue",
    "mouth_cavity": "AM_Mouth_Cavity",
}


def audit_document(document: dict[str, Any]) -> dict[str, Any]:
    nodes = document.get("nodes", [])
    meshes = document.get("meshes", [])
    materials = document.get("materials", [])
    if not isinstance(nodes, list) or not isinstance(meshes, list):
        raise ValueError("glTF nodes and meshes must be arrays")

    names = {node.get("name"): index for index, node in enumerate(nodes)
             if isinstance(node, dict) and isinstance(node.get("name"), str)}
    mesh_names = {mesh.get("name") for mesh in meshes
                  if isinstance(mesh, dict) and isinstance(mesh.get("name"), str)}
    node_meshes = {
        node.get("name"): node.get("mesh")
        for node in nodes if isinstance(node, dict) and isinstance(node.get("name"), str)
    }
    parents: dict[int, int] = {}
    for parent_index, node in enumerate(nodes):
        if not isinstance(node, dict):
            continue
        for child in node.get("children", []):
            if isinstance(child, int) and 0 <= child < len(nodes):
                if child in parents:
                    raise ValueError(f"glTF node {child} has multiple parents")
                parents[child] = parent_index

    def ancestor_names(node_index: int) -> list[str]:
        result = []
        seen = set()
        current = node_index
        while current in parents:
            current = parents[current]
            if current in seen:
                raise ValueError("cycle detected in glTF node hierarchy")
            seen.add(current)
            name = nodes[current].get("name") if isinstance(nodes[current], dict) else None
            if isinstance(name, str):
                result.append(name)
        return result

    entries = {}
    for role, expected_name in REQUIRED_MESH_NODES.items():
        index = names.get(expected_name)
        mesh_index = nodes[index].get("mesh") if index is not None else None
        has_mesh = isinstance(mesh_index, int) and 0 <= mesh_index < len(meshes)
        entries[role] = {
            "node": expected_name,
            "present": index is not None,
            "has_mesh": has_mesh,
            "mesh_name": meshes[mesh_index].get("name") if has_mesh else None,
            "ancestors": ancestor_names(index) if index is not None else [],
        }

    lower_parent_ok = (
        entries["lower_teeth"]["has_mesh"]
        and "c_jaw" in entries["lower_teeth"]["ancestors"]
        and entries["lower_gums"]["has_mesh"]
        and "c_jaw" in entries["lower_gums"]["ancestors"]
    )
    upper_parent_ok = all(
        entries[role]["has_mesh"]
        and any(parent in {"c_head", "c_teeth"} for parent in entries[role]["ancestors"])
        for role in ("upper_teeth", "upper_gums")
    )
    missing = [role for role, item in entries.items() if not item["has_mesh"]]
    return {
        "schema_version": 1,
        "status": "PASS" if not missing and lower_parent_ok and upper_parent_ok else "BLOCKED",
        "mesh_node_inventory": entries,
        "material_names": [m.get("name") for m in materials if isinstance(m, dict)],
        "checks": {
            "all_required_oral_meshes_present": not missing,
            "lower_teeth_and_gums_follow_c_jaw": lower_parent_ok,
            "upper_teeth_and_gums_follow_head_or_teeth_joint": upper_parent_ok,
        },
        "missing_or_invalid_mesh_roles": missing,
        "limitations": [
            "Structural node checks do not prove visual quality, tooth count, material appearance or collision-free animation.",
            "Tongue deformation requires separate pose/render validation; node presence alone is insufficient.",
            "No source GLB is bundled in this repository snapshot; run against the licensed exported asset.",
        ],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("asset", type=Path, help="Exported oral anatomy GLB")
    parser.add_argument("--report", type=Path, help="Optional JSON report path")
    args = parser.parse_args()
    try:
        report = audit_document(load_gltf_document(args.asset))
    except (OSError, ValueError) as exc:
        print(f"Oral geometry audit failed: {exc}")
        return 2
    rendered = json.dumps(report, ensure_ascii=False, indent=2)
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(rendered + "\\n", encoding="utf-8")
    print(rendered)
    return 0 if report["status"] == "PASS" else 1


if __name__ == "__main__":
    raise SystemExit(main())
