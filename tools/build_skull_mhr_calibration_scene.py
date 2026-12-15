"""Build a non-destructive Blender scene containing the Open Anatomy skull and Meta MHR.

This is a measurement/preflight scene only. It deliberately does not move, parent,
skin, weld, or otherwise attach skull geometry to the canonical MHR rig.
"""
import argparse
import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Vector


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    parser = argparse.ArgumentParser()
    parser.add_argument("--mhr-fbx", required=True)
    parser.add_argument("--skull-glb", required=True)
    parser.add_argument("--output-blend", required=True)
    parser.add_argument("--report", required=True)
    return parser.parse_args(argv)


def bounds_world(obj):
    points = [obj.matrix_world @ Vector(corner) for corner in obj.bound_box]
    return {
        "min": [min(p[i] for p in points) for i in range(3)],
        "max": [max(p[i] for p in points) for i in range(3)],
        "dimensions": [max(p[i] for p in points) - min(p[i] for p in points) for i in range(3)],
        "center": [sum(p[i] for p in points) / 8.0 for i in range(3)],
    }


def matrix_rows(matrix):
    return [[float(matrix[r][c]) for c in range(4)] for r in range(4)]


def main():
    args = parse_args()
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)

    bpy.ops.import_scene.fbx(filepath=args.mhr_fbx)
    mhr_objects = list(bpy.context.scene.objects)
    armatures = [o for o in mhr_objects if o.type == "ARMATURE"]
    if len(armatures) != 1:
        raise RuntimeError(f"Expected exactly one MHR armature, found {len(armatures)}")
    armature = armatures[0]
    required = ("c_head", "c_jaw")
    missing = [name for name in required if armature.data.bones.get(name) is None]
    if missing:
        raise RuntimeError(f"Canonical MHR joints missing: {missing}")
    if len(armature.data.bones) != 126:
        raise RuntimeError(f"Expected immutable MHR-126, found {len(armature.data.bones)} joints")

    mhr_meshes = [o for o in mhr_objects if o.type == "MESH"]
    if not mhr_meshes:
        raise RuntimeError("MHR FBX contains no mesh objects")

    # Import extracted skull reference without changing its authored transforms.
    bpy.ops.import_scene.gltf(filepath=args.skull_glb)
    skull_objects = [o for o in bpy.context.scene.objects if o not in mhr_objects]
    skull_meshes = [o for o in skull_objects if o.type == "MESH"]
    by_name = {o.name.lower(): o for o in skull_meshes}
    cranium = next((o for n, o in by_name.items() if n == "skull" or n.startswith("skull.")), None)
    mandible = next((o for n, o in by_name.items() if n == "mandible" or n.startswith("mandible.")), None)
    if cranium is None or mandible is None:
        raise RuntimeError(f"Expected separate skull and mandible meshes; imported {[o.name for o in skull_meshes]}")

    bpy.context.view_layer.update()
    joints = {}
    for name in required:
        bone = armature.data.bones[name]
        world = armature.matrix_world @ bone.matrix_local
        head = armature.matrix_world @ bone.head_local
        tail = armature.matrix_world @ bone.tail_local
        joints[name] = {
            "rest_world_matrix": matrix_rows(world),
            "head_world": [float(v) for v in head],
            "tail_world": [float(v) for v in tail],
            "length_world": float((tail - head).length),
        }

    report = {
        "status": "MEASUREMENT_SCENE_BUILT_NO_ATTACHMENT",
        "blender_version": bpy.app.version_string,
        "coordinate_policy": "source transforms preserved; no automatic axis/unit conversion beyond importer defaults",
        "mhr": {
            "source_file": Path(args.mhr_fbx).name,
            "armature": armature.name,
            "joint_count": len(armature.data.bones),
            "mesh_objects": [{"name": o.name, "vertices": len(o.data.vertices), "bounds_world": bounds_world(o)} for o in mhr_meshes],
            "required_joints": joints,
        },
        "skull_reference": {
            "source_file": Path(args.skull_glb).name,
            "meshes": [
                {"name": o.name, "vertices": len(o.data.vertices), "polygons": len(o.data.polygons),
                 "bounds_world": bounds_world(o),
                 "location": [float(v) for v in o.location],
                 "rotation_euler": [float(v) for v in o.rotation_euler],
                 "scale": [float(v) for v in o.scale]}
                for o in (cranium, mandible)
            ],
        },
        "attachment": {
            "cranium_target": "c_head",
            "mandible_target": "c_jaw",
            "transforms_calibrated": False,
            "objects_parented": False,
            "weights_transferred": False,
            "meshes_welded": False,
            "reason": "No anatomical landmarks or approved alignment transform supplied; this scene is for measurement only."
        },
        "validation": {
            "mhr_126_immutable_contract": "PASS",
            "head_joint_present": "PASS",
            "jaw_joint_present": "PASS",
            "separate_nonempty_skull_and_mandible": "PASS",
            "common_scene_import": "PASS",
            "neutral_alignment": "PENDING_REVIEW",
            "jaw_articulation": "PENDING",
            "ue56_runtime": "PENDING",
        },
    }

    out_blend = Path(args.output_blend)
    out_blend.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(out_blend))
    out_report = Path(args.report)
    out_report.parent.mkdir(parents=True, exist_ok=True)
    out_report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"status": report["status"], "joint_count": 126, "skull": cranium.name, "mandible": mandible.name}))


if __name__ == "__main__":
    main()
