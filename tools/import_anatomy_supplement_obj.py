#!/usr/bin/env python3
"""Import the extracted anatomy OBJ into a disposable Blender scene and export FBX.

The output contains static reference meshes only. No armature, skinning, or MHR
modification is performed.
"""
from __future__ import annotations

import argparse
import collections
import hashlib
import json
import sys
from pathlib import Path


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    p = argparse.ArgumentParser()
    p.add_argument("--source", required=True, type=Path)
    p.add_argument("--metadata", required=True, type=Path)
    p.add_argument("--fbx-output", required=True, type=Path)
    p.add_argument("--report", required=True, type=Path)
    return p.parse_args(argv)


def main():
    args = parse_args()
    metadata = json.loads(args.metadata.read_text(encoding="utf-8"))
    import bpy  # type: ignore

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.obj_import(
        filepath=str(args.source),
        forward_axis="NEGATIVE_Z",
        up_axis="Y",
        use_split_objects=True,
        use_split_groups=True,
        validate_meshes=True,
    )
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    if len(meshes) != len(metadata):
        raise RuntimeError(
            f"OBJ import object count mismatch: imported {len(meshes)}, metadata {len(metadata)}"
        )
    for obj in meshes:
        entry = metadata.get(obj.name)
        if entry is None:
            # Blender may sanitize object names; resolve by the original OBJ object name prefix.
            entry = next((v for v in metadata.values() if v.get("object_name") == obj.name), None)
        if entry is None:
            raise RuntimeError(f"No source metadata for imported object {obj.name}")
        obj["anatomy_source"] = entry["source"]
        obj["anatomy_category"] = entry["category"]
        obj["source_structure_name"] = entry["source_name"]
        obj["source_element_key"] = entry["source_key"]
        obj["license"] = entry["license"]
        obj["reference_only"] = True
        obj["mhr_binding"] = "NONE"

    args.fbx_output.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in meshes:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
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
        embed_textures=False,
        use_custom_props=True,
    )
    if not args.fbx_output.is_file() or args.fbx_output.stat().st_size == 0:
        raise RuntimeError("FBX export did not produce a non-empty file")

    categories = collections.Counter(obj.get("anatomy_category", "unknown") for obj in meshes)
    report = {
        "status": "BLENDER_OBJ_IMPORT_AND_FBX_EXPORT_PASSED",
        "blender": bpy.app.version_string,
        "imported_static_mesh_objects": len(meshes),
        "categories": dict(sorted(categories.items())),
        "fbx": {
            "path": args.fbx_output.name,
            "bytes": args.fbx_output.stat().st_size,
            "sha256": hashlib.sha256(args.fbx_output.read_bytes()).hexdigest(),
        },
        "integration_boundary": {
            "armature_created": False,
            "skeletal_mesh_created": False,
            "skin_weights_transferred": False,
            "mhr_modified": False,
            "runtime_deformation_enabled": False,
        },
    }
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
