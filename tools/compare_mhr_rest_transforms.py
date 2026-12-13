"""Compare MHR and AutoMindAI rest-pose landmarks in a shared Blender scene.

This is a diagnostic comparison only: it never changes either source rig or weights.
Distances are normalized by each rig's pelvis-to-head height before comparison.
The report also inventories every bone and its vertex-group usage for review.
"""
from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Vector
sys.path.insert(0, str(Path(__file__).resolve().parent))
from mhr_parent_chain import compare_semantic_parents

DEFERRED_CHAINS = {
    "Foot.L": {"mhr_chain": ["l_foot", "l_talocrural", "l_subtalar", "l_transversetarsal", "l_ball"],
               "reason": "MHR foot is represented by multiple linked joints; l_foot alone is a near-zero-length pivot."},
    "Foot.R": {"mhr_chain": ["r_foot", "r_talocrural", "r_subtalar", "r_transversetarsal", "r_ball"],
               "reason": "MHR foot is represented by multiple linked joints; r_foot alone is a near-zero-length pivot."},
    "Toe.L": {"mhr_chain": ["l_transversetarsal", "l_ball"], "reason": "Toe/forefoot belongs to the complete MHR foot chain; standalone alias deferred."},
    "Toe.R": {"mhr_chain": ["r_transversetarsal", "r_ball"], "reason": "Toe/forefoot belongs to the complete MHR foot chain; standalone alias deferred."},
    "Thumb.L": {"mhr_chain": ["l_thumb0", "l_thumb1", "l_thumb2", "l_thumb3"], "reason": "MHR thumb has four linked joints while AutoMindAI currently has two segments; defer index-based mapping."},
    "Thumb.R": {"mhr_chain": ["r_thumb0", "r_thumb1", "r_thumb2", "r_thumb3"], "reason": "MHR thumb has four linked joints while AutoMindAI currently has two segments; defer index-based mapping."},
    "Pinky.L": {"mhr_chain": ["l_pinky0", "l_pinky1", "l_pinky2", "l_pinky3"], "reason": "MHR pinky has four linked joints while AutoMindAI currently has three segments; defer index-based mapping."},
    "Pinky.R": {"mhr_chain": ["r_pinky0", "r_pinky1", "r_pinky2", "r_pinky3"], "reason": "MHR pinky has four linked joints while AutoMindAI currently has three segments; defer index-based mapping."},
}

ALIASES = {
    "Head": "c_head", "Neck_01": "c_neck", "Eye.L": "l_eye",
    "Eye.R": "r_eye", "Jaw": "c_jaw",
    "UpperArm.L": "l_uparm", "UpperArm.R": "r_uparm",
    "Forearm.L": "l_lowarm", "Forearm.R": "r_lowarm",
    "Hand.L": "l_wrist", "Hand.R": "r_wrist",
    "Thigh.L": "l_upleg", "Thigh.R": "r_upleg",
    "Shin.L": "l_lowleg", "Shin.R": "r_lowleg",
    "Finger.Index.L.01": "l_index1", "Finger.Index.L.02": "l_index2",
    "Finger.Index.L.03": "l_index3", "Finger.Middle.L.01": "l_middle1",
    "Finger.Middle.L.02": "l_middle2", "Finger.Middle.L.03": "l_middle3",
    "Finger.Ring.L.01": "l_ring1", "Finger.Ring.L.02": "l_ring2",
    "Finger.Ring.L.03": "l_ring3",
    "Finger.Index.R.01": "r_index1", "Finger.Index.R.02": "r_index2",
    "Finger.Index.R.03": "r_index3", "Finger.Middle.R.01": "r_middle1",
    "Finger.Middle.R.02": "r_middle2", "Finger.Middle.R.03": "r_middle3",
    "Finger.Ring.R.01": "r_ring1", "Finger.Ring.R.02": "r_ring2",
    "Finger.Ring.R.03": "r_ring3",
}

# Structural joints are used only to resolve semantic parent chains. They are
# not added to the skin-transfer map and do not authorize weight transfer.
PARENT_ONLY_ALIASES = {
    "Spine_03": "c_spine3",
    "Clavicle.L": "l_clavicle",
    "Clavicle.R": "r_clavicle",
    "Pelvis": "root",
}


def world_point(armature, point):
    return armature.matrix_world @ point


def normalized_rig(armature, left_hip_name, right_hip_name, head_name, left_shoulder_name, right_shoulder_name):
    bones = armature.data.bones
    required = (left_hip_name, right_hip_name, head_name, left_shoulder_name, right_shoulder_name)
    missing = [name for name in required if name not in bones]
    if missing:
        raise ValueError(f"{armature.name}: missing frame landmarks {missing}")
    left_hip = world_point(armature, bones[left_hip_name].head_local)
    right_hip = world_point(armature, bones[right_hip_name].head_local)
    origin = (left_hip + right_hip) * 0.5
    head = world_point(armature, bones[head_name].tail_local)
    up = (head - origin).normalized()
    height = (head - origin).length
    if not math.isfinite(height) or height < 1e-6:
        raise ValueError(f"{armature.name}: invalid Root-to-Head height {height}")
    left = world_point(armature, bones[left_shoulder_name].head_local)
    right = world_point(armature, bones[right_shoulder_name].head_local)
    lateral = right - left
    lateral = lateral - up * lateral.dot(up)
    if lateral.length < 1e-6:
        raise ValueError(f"{armature.name}: shoulder landmarks cannot define lateral axis")
    x_axis = lateral.normalized()
    # For a right-handed frame, +Y = +Z cross +X and +X cross +Y = +Z.
    y_axis = up.cross(x_axis).normalized()
    # Re-orthogonalize to avoid accumulated numerical error.
    x_axis = y_axis.cross(up).normalized()
    return origin, height, (x_axis, y_axis, up)


def project_point(armature, point, frame):
    origin, height, axes = frame
    delta = world_point(armature, point) - origin
    return Vector(tuple(delta.dot(axis) / height for axis in axes))


def project_vector(vector, axes):
    return Vector(tuple(vector.dot(axis) for axis in axes))


def bone_row(armature, name, frame):
    bone = armature.data.bones[name]
    origin, height, axes = frame
    head = project_point(armature, bone.head_local, frame)
    tail = project_point(armature, bone.tail_local, frame)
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


def classify_bone(name):
    lower = name.lower()
    if "_twist" in lower or lower.endswith("_proc"): return "procedural_twist"
    if lower.endswith("_null"): return "terminal_or_null_helper"
    if any(x in lower for x in ("tongue", "teeth", "jaw")): return "facial_oral"
    if "eye" in lower: return "eye"
    if any(x in lower for x in ("thumb", "index", "middle", "ring", "pinky")): return "hand_digit"
    if any(x in lower for x in ("talocrural", "subtalar", "transversetarsal", "ball", "foot")): return "foot_joint"
    if any(x in lower for x in ("upleg", "lowleg", "uparm", "lowarm", "clavicle")): return "limb_segment"
    if any(x in lower for x in ("spine", "neck", "head", "root")): return "axial"
    return "other"

def rig_registry(armature, frame):
    """Return every bone, including unmapped/deformation-helper bones, read-only."""
    group_names = set()
    for obj in bpy.context.scene.objects:
        if obj.type == "MESH" and any(mod.type == "ARMATURE" and mod.object == armature for mod in obj.modifiers):
            group_names.update(group.name for group in obj.vertex_groups)
    records = []
    for bone in armature.data.bones:
        row = bone_row(armature, bone.name, frame)
        records.append({
            "name": bone.name,
            "parent": bone.parent.name if bone.parent else None,
            "head_normalized": row["head_normalized"],
            "tail_normalized": row["tail_normalized"],
            "length_normalized": row["length_normalized"],
            "direction": row["direction"],
            "has_vertex_group": bone.name in group_names,
            "is_deform": bool(bone.use_deform),
            "role_classification": classify_bone(bone.name),
            "skin_influence_status": "vertex_group_present" if bone.name in group_names else "no_vertex_group",
        })
    return records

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

    target_frame = normalized_rig(target, "Thigh.L", "Thigh.R", "Head", "Clavicle.L", "Clavicle.R")
    target_root, target_height, target_axes = target_frame
    mhr_frame = normalized_rig(mhr, "l_upleg", "r_upleg", "c_head", "l_clavicle", "r_clavicle")
    mhr_root, mhr_height, mhr_axes = mhr_frame
    rows = {}
    target_parent_by_name = {
        bone.name: bone.parent.name if bone.parent else None
        for bone in target.data.bones
    }
    mhr_parent_by_name = {
        bone.name: bone.parent.name if bone.parent else None
        for bone in mhr.data.bones
    }
    semantic_reverse_aliases = {
        name: name for name in set(ALIASES) | set(PARENT_ONLY_ALIASES)
    }
    semantic_reverse_aliases.update({
        mhr_name: target_name
        for target_name, mhr_name in {**ALIASES, **PARENT_ONLY_ALIASES}.items()
    })
    for target_name, mhr_name in ALIASES.items():
        if target_name not in target.data.bones or mhr_name not in mhr.data.bones:
            rows[target_name] = {"status": "MISSING", "target_bone": target_name, "mhr_bone": mhr_name}
            continue
        t = bone_row(target, target_name, target_frame)
        m = bone_row(mhr, mhr_name, mhr_frame)
        head_delta = Vector(t["head_normalized"]) - Vector(m["head_normalized"])
        tail_delta = Vector(t["tail_normalized"]) - Vector(m["tail_normalized"])
        dot = max(-1.0, min(1.0, sum(a*b for a, b in zip(t["direction"], m["direction"]))))
        angle = math.degrees(math.acos(dot)) if t["length_normalized"] > 1e-9 and m["length_normalized"] > 1e-9 else None
        parent_relation, expected_target_parent = compare_semantic_parents(
            t["parent"], target_parent_by_name,
            m["parent"], mhr_parent_by_name,
            semantic_reverse_aliases,
        )
        rows[target_name] = {
            "status": "COMPARED", "target_bone": target_name, "mhr_bone": mhr_name,
            "parent_relation": parent_relation,
            "expected_target_parent_from_mhr": expected_target_parent,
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
        "coordinate_policy": "Each rig independently aligned to a right-handed anatomical frame: origin at midpoint of left/right hip (upper-leg) heads, +Z toward Head tail, +X from left to right clavicle projected perpendicular to +Z, +Y = +Z cross +X; positions and lengths normalized by pelvis-to-head height.",
        "target_armature": target.name,
        "mhr_armature": mhr.name,
        "target_pelvis_to_head_height_scene_units": round(target_height, 8),
        "mhr_pelvis_to_head_height_scene_units": round(mhr_height, 8),
        "scale_diagnostic": {
            "status": "REVIEW_REQUIRED" if abs(target_height / mhr_height - 1.0) > 0.05 else "WITHIN_5_PERCENT",
            "target_to_mhr_height_ratio": round(target_height / mhr_height, 8),
            "uniform_scale_factor_to_match_mhr_height": round(mhr_height / target_height, 8),
            "automatic_scale_applied": False,
            "interpretation": (
                "The rigs use different scene-space pelvis-to-head heights. The factor is diagnostic only; "
                "do not apply it globally until mesh bounds, armature object transforms, FBX unit settings, "
                "and corresponding anatomical landmarks have been checked."
            ),
        },
        "mapped_joint_count": len(compared),
        "required_joint_count": len(ALIASES),
        "deferred_joint_count": len(DEFERRED_CHAINS),
        "deferred_joint_mappings": DEFERRED_CHAINS,
        "missing_joints": missing,
        "joint_comparisons": rows,
        "bone_registry": {
            "target_count": len(target.data.bones),
            "mhr_count": len(mhr.data.bones),
            "target_bones": rig_registry(target, target_frame),
            "mhr_bones": rig_registry(mhr, mhr_frame),
        },
        "limitations": [
            "This compares normalized rest-pose landmarks and bone directions only.",
            "It does not prove bind-matrix equivalence, local joint-axis equivalence, skin deformation quality, or animation retargeting quality.",
            "Parent-chain differences are reported per mapped joint; unmapped intermediate MHR bones require chain-level review.",
            "Direction angles compare head-to-tail landmarks and can be affected by rig-specific bone roll and endpoint conventions.",
            "No source rig, mesh, weights, or FBX/GLB assets are modified.",
            "Neck_02 has no exact MHR semantic alias and is intentionally excluded from automatic mapping; this creates a parent-chain difference at Head that requires explicit retargeting review.",
            "MHR pinky chains contain four linked joints while AutoMindAI pinky chains contain three; both pinky mappings are deferred rather than shifted by index.",
        ],
    }
    args.out.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"status": result["status"], "mapped": len(compared), "missing": missing,
                      "deferred_chains": sorted(DEFERRED_CHAINS),
                      "target_pelvis_to_head_height": target_height, "mhr_pelvis_to_head_height": mhr_height}))


if __name__ == "__main__":
    main()
