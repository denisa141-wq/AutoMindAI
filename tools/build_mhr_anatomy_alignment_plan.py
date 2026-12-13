#!/usr/bin/env python3
"""Build a read-only anatomy alignment plan from MHR audit reports.

This tool does not move meshes, bones, armatures, or skin weights. It converts
measured rest-pose differences into a region-by-region calibration worklist.
"""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path

REGIONS = {
    "head_neck": ("Head", "Neck_01", "Eye.L", "Eye.R", "Jaw"),
    "torso_pelvis": ("Spine_03", "Pelvis"),
    "left_arm": ("UpperArm.L", "Forearm.L", "Hand.L"),
    "right_arm": ("UpperArm.R", "Forearm.R", "Hand.R"),
    "left_leg": ("Thigh.L", "Shin.L"),
    "right_leg": ("Thigh.R", "Shin.R"),
    "left_hand_digits": tuple(k for k in (
        "Finger.Index.L.01", "Finger.Index.L.02", "Finger.Index.L.03",
        "Finger.Middle.L.01", "Finger.Middle.L.02", "Finger.Middle.L.03",
        "Finger.Ring.L.01", "Finger.Ring.L.02", "Finger.Ring.L.03")),
    "right_hand_digits": tuple(k for k in (
        "Finger.Index.R.01", "Finger.Index.R.02", "Finger.Index.R.03",
        "Finger.Middle.R.01", "Finger.Middle.R.02", "Finger.Middle.R.03",
        "Finger.Ring.R.01", "Finger.Ring.R.02", "Finger.Ring.R.03")),
}
DEFERRED = ("Foot.L", "Foot.R", "Toe.L", "Toe.R",
            "Thumb.L", "Thumb.R", "Pinky.L", "Pinky.R")


def _finite_number(value):
    return isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value)


def _mean(values):
    return round(sum(values) / len(values), 7) if values else None


def build_plan(comparison: dict, object_frames: dict) -> dict:
    if comparison.get("schema_version") != 1 or object_frames.get("schema_version") != 1:
        raise ValueError("Unsupported audit report schema")
    mhr_objects = object_frames.get("mhr", {}).get("objects", [])
    legacy_objects = object_frames.get("legacy_avatar", {}).get("objects", [])
    mhr_rigs = [o for o in mhr_objects if o.get("type") == "ARMATURE"]
    legacy_rigs = [o for o in legacy_objects if o.get("type") == "ARMATURE"]
    if len(mhr_rigs) != 1 or mhr_rigs[0].get("bone_count") != 126:
        raise ValueError("Expected exactly one 126-bone MHR armature")
    if len(legacy_rigs) != 1 or legacy_rigs[0].get("bone_count") != 66:
        raise ValueError("Expected exactly one isolated 66-bone legacy comparison rig")

    rows = comparison.get("joint_comparisons", {})
    if not isinstance(rows, dict) or not rows:
        raise ValueError("No joint comparison rows available")

    regions = {}
    assigned = set()
    for region, names in REGIONS.items():
        selected = []
        for name in names:
            row = rows.get(name)
            if not isinstance(row, dict) or row.get("status") != "COMPARED":
                continue
            assigned.add(name)
            angle = row.get("bone_direction_angle_degrees")
            head = row.get("head_position_delta_normalized")
            tail = row.get("tail_position_delta_normalized")
            if not all(_finite_number(v) for v in (angle, head, tail)):
                raise ValueError(f"Invalid numeric comparison for {name}")
            selected.append({
                "joint": name,
                "direction_delta_degrees": round(angle, 4),
                "head_offset_normalized": round(head, 7),
                "tail_offset_normalized": round(tail, 7),
                "parent_relation": row.get("parent_relation"),
                "length_ratio_legacy_to_mhr": row.get("length_ratio_target_to_mhr"),
            })
        if selected:
            regions[region] = {
                "joint_count": len(selected),
                "mean_head_offset_normalized": _mean([r["head_offset_normalized"] for r in selected]),
                "mean_tail_offset_normalized": _mean([r["tail_offset_normalized"] for r in selected]),
                "max_direction_delta_degrees": max(r["direction_delta_degrees"] for r in selected),
                "joints": selected,
                "status": "REQUIRES_GEOMETRY_CALIBRATION",
            }

    scale = comparison.get("scale_diagnostic", {})
    ratio = scale.get("target_to_mhr_height_ratio")
    factor = scale.get("uniform_scale_factor_to_match_mhr_height")
    if not (_finite_number(ratio) and ratio > 0 and _finite_number(factor) and factor > 0):
        raise ValueError("Missing or invalid diagnostic scale values")

    missing = sorted(set(rows) - assigned)
    return {
        "schema_version": 1,
        "status": "CALIBRATION_PLAN_ONLY",
        "rigs": {
            "primary": {"name": mhr_rigs[0]["name"], "bone_count": 126},
            "legacy_comparison_only": {"name": legacy_rigs[0]["name"], "bone_count": 66},
        },
        "scale_diagnostic": {
            "legacy_to_mhr_pelvis_head_ratio": round(ratio, 7),
            "candidate_uniform_factor": round(factor, 7),
            "applied": False,
            "warning": "Diagnostic only. Do not apply globally; inspect mesh bounds, unit conventions and anatomical landmarks first.",
        },
        "regions": regions,
        "deferred_chains": list(DEFERRED),
        "unassigned_comparisons": missing,
        "recommended_order": [
            "verify common world axes and unit conventions",
            "calibrate pelvis and torso landmarks on a disposable geometry copy",
            "calibrate shoulder, elbow, wrist and hip/knee/ankle landmarks",
            "calibrate head, jaw and eye landmarks",
            "resolve finger and foot multi-joint chains explicitly",
            "run deformation and symmetry tests before any staged weight transfer",
        ],
        "safety": {
            "source_meshes_modified": False,
            "armatures_modified": False,
            "skin_weights_modified": False,
            "automatic_transform_allowed": False,
            "legacy_avatar_allowed_in_runtime": False,
            "mhr_126_is_primary": True,
        },
    }


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--comparison", type=Path, required=True)
    parser.add_argument("--object-frames", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    comparison = json.loads(args.comparison.read_text(encoding="utf-8"))
    frames = json.loads(args.object_frames.read_text(encoding="utf-8"))
    report = build_plan(comparison, frames)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"status": report["status"], "regions": len(report["regions"]),
                      "mhr_bones": 126, "legacy_bones": 66,
                      "transforms_applied": False, "weights_modified": False}))


if __name__ == "__main__":
    main()
