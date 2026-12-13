"""Compare MHR and AutoMindAI rest-pose landmarks in a shared Blender scene.

This is a diagnostic comparison only: it never changes either source rig or weights.
Distances are normalized by each rig's Root-to-Head height before comparison.
"""
from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Vector

ALIASES = {
    "Head": "c_head", "Neck_01": "c_neck", "Eye.L": "l_eye",
    "Eye.R": "r_eye", "Jaw": "c_jaw",
    "UpperArm.L": "l_uparm", "UpperArm.R": "r_uparm",
    "Forearm.L": "l_lowarm", "Forearm.R": "r_lowarm",
    "Hand.L": "l_wrist", "Hand.R": "r_wrist",
    "Thumb.L.01": "l_thumb1", "Thumb.L.02": "l_thumb2",
    "Thumb.R.01": "r_thumb1", "Thumb.R.02": "r_thumb2",
    "Thigh.L": "l_upleg", "Thigh.R": "r_upleg",
    "Shin.L": "l_lowleg", "Shin.R": "r_lowleg",
    "Foot.L": "l_foot", "Foot.R": "r_foot",
    "Toe.L": "l_ball", "Toe.R": "r_ball",
    "Finger.Index.L.01": "l_index1", "Finger.Index.L.02": "l_index2",
    "Finger.Index.L.03": "l_index3", "Finger.Middle.L.01": "l_middle1",
    "Finger.Middle.L.02": "l_middle2", "Finger.Middle.L.03": "l_middle3",
    "Finger.Ring.L.01": "l_ring1", "Finger.Ring.L.02": "l_ring2",
    "Finger.Ring.L.03": "l_ring3", "Finger.Pinky.L.01": "l_pinky0",
    "Finger.Pinky.L.02": "l_pinky1", "Finger.Pinky.L.03": "l_pinky2",
    "Finger.Index.R.01": "r_index1", "Finger.Index.R.02": "r_index2",
    "Finger.Index.R.03": "r_index3", "Finger.Middle.R.01": "r_middle1",
    "Finger.Middle.R.02": "r_middle2", "Finger.Middle.R.03": "r_middle3",
    "Finger.Ring.R.01": "r_ring1", "Finger.Ring.R.02": "r_ring2",
    "Finger.Ring.R.03": "r_ring3", "Finger.Pinky.R.01": "r_pinky0",
    "Finger.Pinky.R.02": "r_pinky1", "Finger.Pinky.R.03": "r_pinky2",
}


def world_point(armature, point):
    return armature.matrix_world @ point


def normalized_rig(armature, root_name, head_name):
    bones = armature.data.bones
    if root_name not in bones or head_name not in bones:
        raise ValueError(f"{armature.name}: missing normalization landmarks {root_name}/{head_name}")
    root = world_point(armature, bones[root_name].head_local)
    head = world_point(armature, bones[head_name].tail_local)
    height = (head - root).length
    if not math.isfinite(height) or height < 1e-6:
        raise ValueError(f"{armature.name}: invalid Root-to-Head height {height}")
    z_axis = Vector((0.0, 0.0, 1.0))
    return root, height, z_axis


def bone_row(armature, name, origin, height):
    bone = armature.data.bones[name]
    head = (world_point(armature, bone.head_local) - origin) / height
    tail = (world_point(armature, bone.tail_local) - origin) / height
    vector = tail - head
    length = vector.length
    direction = vector.normalized() if length > 1e-9 else Vector((0, 0, 0))
    return {
        "head_normalized": [round(float(v), 7) for v in head],
        "tail_normalized": [round(float(v), 7) for v in tail],
        "length_normalized": round(float(length), 7),
        "direction": [round(float(v), 7) for v in direction],
        "parent": bone.parent.name if bone.parent else None,
    }


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser()
    parser.add_argument("--mhr-fbx", type=Path, required=True)
    parser.add_argument("--target-glb", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args(argv)
    for path in (args.mhr_fbx, args.target_glb):
        if not path.is_file():
            raise FileNotFoundError(path)

    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.fbx(filepath=str(args.mhr_fbx.resolve()), use_anim=False)
    mhr_arms = [o for o in bpy.context.scene.objects if o.type == "ARMATURE"]
    if len(mhr_arms) != 1:
        raise RuntimeError(f"Expected one MHR armature, found {len(mhr_arms)}")
    mhr = mhr_arms[0]

    bpy.ops.import_scene.gltf(filepath=str(args.target_glb.resolve()))
    target_arms = [o for o in bpy.context.scene.objects if o.type == "ARMATURE" and o != mhr]
    if len(target_arms) != 1:
        raise RuntimeError(f"Expected one AutoMindAI armature, found {len(target_arms)}")
    target = target_arms[0]

    target_root, target_height, _ = normalized_rig(target, "Root", "Head")
    mhr_root, mhr_height, _ = normalized_rig(mhr, "root", "c_head")
    rows = {}
    for target_name, mhr_name in ALIASES.items():
        if target_name not in target.data.bones or mhr_name not in mhr.data.bones:
            rows[target_name] = {"status": "MISSING", "target_bone": target_name, "mhr_bone": mhr_name}
            continue
        t = bone_row(target, target_name, target_root, target_height)
        m = bone_row(mhr, mhr_name, mhr_root, mhr_height)
        head_delta = Vector(t["head_normalized"]) - Vector(m["head_normalized"])
        tail_delta = Vector(t["tail_normalized"]) - Vector(m["tail_normalized"])
        dot = max(-1.0, min(1.0, sum(a*b for a, b in zip(t["direction"], m["direction"]))))
        angle = math.degrees(math.acos(dot)) if t["length_normalized"] > 1e-9 and m["length_normalized"] > 1e-9 else None
        rows[target_name] = {
            "status": "COMPARED", "target_bone": target_name, "mhr_bone": mhr_name,
            "target": t, "mhr": m,
            "head_position_delta_normalized": round(head_delta.length, 7),
            "tail_position_delta_normalized": round(tail_delta.length, 7),
            "length_ratio_target_to_mhr": round(t["length_normalized"] / m["length_normalized"], 7)
                if m["length_normalized"] > 1e-9 else None,
            "bone_direction_angle_degrees": round(angle, 4) if angle is not None else None,
        }

    compared = [v for v in rows.values() if v["status"] == "COMPARED"]
    missing = [k for k, v in rows.items() if v["status"] != "COMPARED"]
    args.out.parent.mkdir(parents=True, exist_ok=True)
    result = {
        "schema_version": 1,
        "status": "REVIEW_REQUIRED",
        "source_mhr": str(args.mhr_fbx.name),
        "source_target": str(args.target_glb.name),
        "blender_version": bpy.app.version_string,
        "coordinate_policy": "Blender world coordinates after native FBX/glTF import; each rig independently translated to Root-head and uniformly normalized by Root-head to Head-tail height.",
        "target_armature": target.name,
        "mhr_armature": mhr.name,
        "target_root_to_head_height_scene_units": round(target_height, 8),
        "mhr_root_to_head_height_scene_units": round(mhr_height, 8),
        "mapped_joint_count": len(compared),
        "required_joint_count": len(ALIASES),
        "missing_joints": missing,
        "joint_comparisons": rows,
        "limitations": [
            "This compares normalized rest-pose landmarks and bone directions only.",
            "It does not prove bind-matrix equivalence, local joint-axis equivalence, skin deformation quality, or animation retargeting quality.",
            "Parent-chain differences and coordinate conventions require expert review before weight transfer.",
            "No source rig, mesh, weights, or FBX/GLB assets are modified.",
            "Neck_02 has no exact MHR semantic alias and is intentionally excluded from automatic mapping.",
        ],
    }
    args.out.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"status": result["status"], "mapped": len(compared), "missing": missing,
                      "target_height": target_height, "mhr_height": mhr_height}))


if __name__ == "__main__":
    main()
