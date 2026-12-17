#!/usr/bin/env python3
"""Validate and export the pinned Écorché GLB as a separate UE reference asset.

Run with Blender 4.2+:
  blender --background --python-exit-code 1 --python tools/import_ecorche_reference.py -- \
    --source /path/ecorche.glb --catalog /path/ecorche.structures.json \
    --fbx-output /path/ecorche-reference-unreal.fbx \
    --report /path/ecorche-import-report.json

This script never binds the source meshes to MHR and never creates skin weights.
"""
from __future__ import annotations

import argparse
import collections
import hashlib
import json
import struct
import sys
from pathlib import Path

EXPECTED_CATALOG = 634
EXPECTED_COUNTS = {
    "bone": 198,
    "cartilage": 42,
    "deep muscles": 159,
    "superficial muscles": 203,
    "tooth": 28,
    "eye": 4,
}


def parse_args() -> argparse.Namespace:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", required=True, type=Path)
    parser.add_argument("--catalog", required=True, type=Path)
    parser.add_argument("--fbx-output", required=True, type=Path)
    parser.add_argument("--report", required=True, type=Path)
    return parser.parse_args(argv)


def validate_glb(path: Path) -> dict:
    data = path.read_bytes()
    if len(data) < 20:
        raise ValueError("GLB is truncated (less than 20 bytes)")
    magic, version, declared_length = struct.unpack_from("<4sII", data, 0)
    if magic != b"glTF" or version != 2:
        raise ValueError("Expected a binary glTF 2.0 file")
    if declared_length != len(data):
        raise ValueError(f"GLB length mismatch: header={declared_length}, actual={len(data)}")
    json_length, json_type = struct.unpack_from("<II", data, 12)
    if json_type != 0x4E4F534A or 20 + json_length > len(data):
        raise ValueError("Invalid GLB JSON chunk")
    document = json.loads(data[20 : 20 + json_length].decode("utf-8").rstrip(" \\t\\r\\n\\0"))
    if document.get("asset", {}).get("version") != "2.0":
        raise ValueError("GLB asset.version is not 2.0")
    return {
        "bytes": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "glb_version": version,
        "asset_version": document["asset"]["version"],
        "node_count": len(document.get("nodes", [])),
        "mesh_count": len(document.get("meshes", [])),
        "extensions_used": document.get("extensionsUsed", []),
    }


def validate_catalog(path: Path) -> dict:
    rows = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(rows, list) or len(rows) != EXPECTED_CATALOG:
        raise ValueError(f"Expected {EXPECTED_CATALOG} catalog entries")
    tissues = collections.Counter()
    layers = collections.Counter()
    for row in rows:
        if not isinstance(row, dict) or not row.get("name") or not row.get("layer"):
            raise ValueError("Catalog contains an entry without name/layer")
        layers[row["layer"]] += 1
        tissues[row.get("tissue", "muscle_mesh")] += 1
    actual = {
        "bone": tissues["bone"],
        "cartilage": tissues["cartilage"],
        "deep muscles": layers["deep muscles"],
        "superficial muscles": layers["superficial muscles"],
        "tooth": tissues["tooth"],
        "eye": tissues["eye"],
    }
    if actual != EXPECTED_COUNTS:
        raise ValueError(f"Catalog count mismatch: {actual}")
    return {
        "entries": len(rows),
        "layer_counts": dict(sorted(layers.items())),
        "tissue_counts": dict(sorted(tissues.items())),
        "unique_names": len({row["name"] for row in rows}),
    }


def main() -> int:
    args = parse_args()
    glb_report = validate_glb(args.source)
    catalog_report = validate_catalog(args.catalog)

    import bpy  # type: ignore

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(args.source))
    mesh_objects = [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]
    if len(mesh_objects) < EXPECTED_CATALOG:
        raise RuntimeError(
            f"Blender imported only {len(mesh_objects)} mesh objects; expected at least {EXPECTED_CATALOG}"
        )
    if not mesh_objects:
        raise RuntimeError("No mesh objects were imported")

    args.fbx_output.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in mesh_objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = mesh_objects[0]
    bpy.ops.export_scene.fbx(
        filepath=str(args.fbx_output),
        use_selection=True,
        object_types={"MESH"},
        use_mesh_modifiers=False,
        add_leaf_bones=False,
        bake_anim=False,
        apply_scale_options="FBX_SCALE_ALL",
        axis_forward="-Z",
        axis_up="Y",
        path_mode="COPY",
        embed_textures=True,
        use_custom_props=True,
    )
    if not args.fbx_output.is_file() or args.fbx_output.stat().st_size == 0:
        raise RuntimeError("FBX export did not produce a non-empty file")

    report = {
        "status": "BLENDER_IMPORT_AND_FBX_EXPORT_PASSED",
        "source": glb_report,
        "catalog": catalog_report,
        "blender": bpy.app.version_string,
        "imported_mesh_objects": len(mesh_objects),
        "fbx": {
            "path": args.fbx_output.name,
            "bytes": args.fbx_output.stat().st_size,
            "sha256": hashlib.sha256(args.fbx_output.read_bytes()).hexdigest(),
        },
        "integration_boundary": {
            "skeletal_mesh": False,
            "armature_created": False,
            "mhr_modified": False,
            "skin_weights_transferred": False,
            "runtime_deformation_enabled": False,
        },
        "review_required": [
            "Inspect FBX in Unreal Engine 5.6 for scale, axes, materials, vertex colours and object separation.",
            "Écorché is a single adult male anatomy reference, not a rigged avatar.",
            "Tendons are represented only by colour transitions on selected muscle surfaces, not as a complete independent tendon inventory.",
            "Ligaments, joint capsules, organs, vessels, nerves and skin are not included.",
        ],
    }
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2) + "\\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
