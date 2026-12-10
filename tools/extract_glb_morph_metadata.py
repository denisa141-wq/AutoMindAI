#!/usr/bin/env python3
"""Extract stable, per-mesh morph metadata from a glTF 2.0 avatar.

The output preserves each mesh's own target order. It does not claim that a
Qt RuntimeLoader instance is controllable; a renderer must resolve this
metadata against the corresponding runtime Model before applying weights.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

try:
    from tools.validate_avatar_glb import ValidationError, load_gltf_document, validate_manifest_schema
except ModuleNotFoundError:  # direct execution from tools/
    from validate_avatar_glb import ValidationError, load_gltf_document, validate_manifest_schema


def extract_morph_metadata(document: dict[str, Any], manifest: dict[str, Any]) -> dict[str, Any]:
    validate_manifest_schema(manifest)
    meshes = document.get("meshes", [])
    nodes = document.get("nodes", [])
    if not isinstance(meshes, list) or not isinstance(nodes, list):
        raise ValidationError("glTF meshes and nodes must be arrays")

    node_instances: dict[int, list[str]] = {}
    for node_index, node in enumerate(nodes):
        if not isinstance(node, dict):
            raise ValidationError(f"node[{node_index}] must be an object")
        mesh_index = node.get("mesh")
        if mesh_index is None:
            continue
        if not isinstance(mesh_index, int) or isinstance(mesh_index, bool) or not 0 <= mesh_index < len(meshes):
            raise ValidationError(f"node[{node_index}] has invalid mesh index: {mesh_index!r}")
        node_name = node.get("name", f"node[{node_index}]")
        if not isinstance(node_name, str) or not node_name:
            raise ValidationError(f"node[{node_index}] has invalid name")
        node_instances.setdefault(mesh_index, []).append(node_name)

    required = manifest.get("required_morph_targets", [])
    if not isinstance(required, list) or not all(isinstance(x, str) and x for x in required):
        raise ValidationError("manifest.required_morph_targets must be an array of non-empty strings")

    extracted: list[dict[str, Any]] = []
    globally_available: set[str] = set()
    for mesh_index, mesh in enumerate(meshes):
        if not isinstance(mesh, dict):
            raise ValidationError(f"mesh[{mesh_index}] must be an object")
        extras = mesh.get("extras", {})
        names = extras.get("targetNames") if isinstance(extras, dict) else None
        primitives = mesh.get("primitives", [])
        if not isinstance(primitives, list) or not primitives:
            raise ValidationError(f"mesh[{mesh_index}] must contain primitives")
        primitive_counts: list[int] = []
        for primitive_index, primitive in enumerate(primitives):
            if not isinstance(primitive, dict):
                raise ValidationError(f"mesh[{mesh_index}].primitive[{primitive_index}] must be an object")
            targets = primitive.get("targets", [])
            if not isinstance(targets, list):
                raise ValidationError(f"mesh[{mesh_index}].primitive[{primitive_index}].targets must be an array")
            primitive_counts.append(len(targets))
        if names is None:
            if any(primitive_counts):
                raise ValidationError(f"mesh[{mesh_index}] has morph targets but no extras.targetNames")
            continue
        if not isinstance(names, list) or not names or not all(isinstance(x, str) and x for x in names):
            raise ValidationError(f"mesh[{mesh_index}].extras.targetNames must be non-empty strings")
        if len(set(names)) != len(names):
            raise ValidationError(f"mesh[{mesh_index}] contains duplicate morph target names")
        if any(count != len(names) for count in primitive_counts):
            raise ValidationError(f"mesh[{mesh_index}] morph target names/count mismatch: {len(names)} names, primitive counts {primitive_counts}")
        globally_available.update(names)
        extracted.append({
            "mesh_index": mesh_index,
            "mesh_name": mesh.get("name", f"mesh[{mesh_index}]"),
            "node_names": sorted(node_instances.get(mesh_index, [])),
            "target_count": len(names),
            "targets": [{"name": name, "index": index} for index, name in enumerate(names)],
        })

    missing = sorted(set(required) - globally_available)
    if missing:
        raise ValidationError("missing required morph targets: " + ", ".join(missing))
    return {
        "schema_version": 1,
        "asset_version": document.get("asset", {}).get("version"),
        "required_targets": required,
        "available_targets": sorted(globally_available),
        "meshes": extracted,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("asset", type=Path)
    parser.add_argument("--manifest", type=Path, default=Path(__file__).resolve().parents[1] / "assets" / "avatar_rig_manifest.json")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args(argv)
    try:
        manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
        document = load_gltf_document(args.asset)
        result = extract_morph_metadata(document, manifest)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(result, indent=2, ensure_ascii=False) + "\\n", encoding="utf-8")
    except (OSError, json.JSONDecodeError, ValidationError, AttributeError) as exc:
        print(f"Morph metadata extraction failed: {exc}", file=sys.stderr)
        return 2
    print(f"Extracted {len(result['available_targets'])} unique morph targets from {len(result['meshes'])} meshes.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
