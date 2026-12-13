#!/usr/bin/env python3
"""Measure exported avatar proportions from the actual GLB mesh bounds.

Run with Blender:
  blender --background --python tools/validate_avatar_proportions.py -- --asset avatar.glb --report report.json

The GLB exporter appends the `Mesh` suffix to source object names. The head
measurement therefore targets the exported Face_MorphsMesh object, not the
unexported Blender source name Face_Morphs. This is an art-direction measurement,
not a medical anthropometry validator.
"""
import argparse
import json
import math
import sys
from pathlib import Path

import bpy


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    parser = argparse.ArgumentParser()
    parser.add_argument("--asset", required=True)
    parser.add_argument("--report")
    parser.add_argument("--enforce", action="store_true")
    parser.add_argument("--head-min", type=float, default=0.125)
    parser.add_argument("--head-max", type=float, default=0.14)
    return parser.parse_args(argv)


def world_bounds(objects):
    points = []
    depsgraph = bpy.context.evaluated_depsgraph_get()
    for obj in objects:
        if obj.type != "MESH":
            continue
        evaluated = obj.evaluated_get(depsgraph)
        mesh = evaluated.to_mesh()
        try:
            matrix = evaluated.matrix_world
            points.extend(matrix @ vertex.co for vertex in mesh.vertices)
        finally:
            evaluated.to_mesh_clear()
    if not points:
        raise RuntimeError("No mesh vertices found in imported GLB")
    return (
        [min(p[i] for p in points) for i in range(3)],
        [max(p[i] for p in points) for i in range(3)],
    )


def main():
    args = parse_args()
    asset = Path(args.asset).resolve()
    if not asset.is_file():
        raise FileNotFoundError(asset)

    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.gltf(filepath=str(asset))

    meshes = [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]
    # Blender's glTF exporter names this mesh Face_MorphsMesh.
    head_meshes = [obj for obj in meshes if obj.name == "Face_MorphsMesh"]
    if len(head_meshes) != 1:
        names = [obj.name for obj in meshes if "Face" in obj.name or "Head" in obj.name]
        raise RuntimeError(
            "Expected exactly one exported Face_MorphsMesh; "
            f"found {len(head_meshes)}. Related meshes: {names}"
        )

    body_min, body_max = world_bounds(meshes)
    head_min, head_max = world_bounds(head_meshes)
    stature = body_max[2] - body_min[2]
    head_height = head_max[2] - head_min[2]
    if not math.isfinite(stature) or stature <= 0:
        raise RuntimeError(f"Invalid exported stature: {stature}")
    ratio = head_height / stature

    result = {
        "schema_version": 1,
        "asset": asset.name,
        "measurement": "exported_mesh_world_bounds",
        "head_mesh": head_meshes[0].name,
        "stature": stature,
        "head_mesh_height": head_height,
        "head_height_to_stature": ratio,
        "target_band": [args.head_min, args.head_max],
        "within_target_band": args.head_min <= ratio <= args.head_max,
        "body_bounds_min": body_min,
        "body_bounds_max": body_max,
        "head_bounds_min": head_min,
        "head_bounds_max": head_max,
        "limitations": [
            "Uses the Face_MorphsMesh bounds, not clinical cranial anthropometry.",
            "Total stature uses all exported mesh geometry, including hair and footwear.",
            "This is an art-direction regression measurement, not medical validation.",
        ],
    }
    rendered = json.dumps(result, indent=2, sort_keys=True)
    print(rendered)
    if args.report:
        Path(args.report).resolve().write_text(rendered + "\\n", encoding="utf-8")
    if args.enforce and not result["within_target_band"]:
        raise SystemExit(
            f"Head/stature ratio {ratio:.4f} is outside "
            f"[{args.head_min:.3f}, {args.head_max:.3f}]"
        )


if __name__ == "__main__":
    main()
