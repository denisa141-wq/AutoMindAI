#!/usr/bin/env python3
"""Create a read-only anatomical landmark calibration dataset.

The input is the MHR-vs-legacy rest-transform comparison JSON. Output rows
retain each rig's independently normalized coordinate frame. No transforms,
armatures, meshes, bind matrices, or skin weights are edited.
"""
from __future__ import annotations
import argparse
import csv
import json
import math
from pathlib import Path

REGIONS = {
    "pelvis_torso": ("Pelvis", "Spine_03"),
    "head_neck": ("Neck_01", "Head", "Eye.L", "Eye.R", "Jaw"),
    "left_arm": ("UpperArm.L", "Forearm.L", "Hand.L"),
    "right_arm": ("UpperArm.R", "Forearm.R", "Hand.R"),
    "left_leg": ("Thigh.L", "Shin.L", "Foot.L", "Toe.L"),
    "right_leg": ("Thigh.R", "Shin.R", "Foot.R", "Toe.R"),
    "left_hand_digits": tuple(
        f"Finger.{finger}.L.{segment:02d}"
        for finger in ("Index", "Middle", "Ring") for segment in (1, 2, 3)
    ),
    "right_hand_digits": tuple(
        f"Finger.{finger}.R.{segment:02d}"
        for finger in ("Index", "Middle", "Ring") for segment in (1, 2, 3)
    ),
}

def _vec3(value, label):
    if (not isinstance(value, list) or len(value) != 3 or
        any(isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v) for v in value)):
        raise ValueError(f"{label}: expected finite 3D vector")
    return [float(v) for v in value]

def build_dataset(comparison: dict) -> dict:
    if comparison.get("schema_version") != 1:
        raise ValueError("unsupported comparison schema")
    source_rows = comparison.get("joint_comparisons")
    if not isinstance(source_rows, dict) or not source_rows:
        raise ValueError("joint_comparisons missing")
    region_for = {joint: region for region, joints in REGIONS.items() for joint in joints}
    landmarks = []
    for joint, row in sorted(source_rows.items()):
        if not isinstance(row, dict) or row.get("status") != "COMPARED":
            continue
        rig_points = {}
        for rig in ("target", "mhr"):
            side = row.get(rig)
            if not isinstance(side, dict):
                raise ValueError(f"{joint}: missing {rig} landmark data")
            rig_points[rig] = {
                "head": _vec3(side.get("head_normalized"), f"{joint}.{rig}.head"),
                "tail": _vec3(side.get("tail_normalized"), f"{joint}.{rig}.tail"),
                "direction": _vec3(side.get("direction"), f"{joint}.{rig}.direction"),
            }
        angle = row.get("bone_direction_angle_degrees")
        head_delta = row.get("head_position_delta_normalized")
        tail_delta = row.get("tail_position_delta_normalized")
        for value, label in ((angle, "angle"), (head_delta, "head_delta"), (tail_delta, "tail_delta")):
            if isinstance(value, bool) or not isinstance(value, (int, float)) or not math.isfinite(value):
                raise ValueError(f"{joint}: invalid {label}")
        landmarks.append({
            "joint": joint,
            "region": region_for.get(joint, "unclassified"),
            "target": rig_points["target"],
            "mhr": rig_points["mhr"],
            "direction_delta_degrees": round(float(angle), 4),
            "head_delta_normalized": round(float(head_delta), 7),
            "tail_delta_normalized": round(float(tail_delta), 7),
            "calibration_required": bool(angle > 15 or head_delta > 0.03 or tail_delta > 0.03),
        })
    if not landmarks:
        raise ValueError("no compared anatomical landmarks")
    regions = {}
    for item in landmarks:
        bucket = regions.setdefault(item["region"], {"joint_count": 0, "max_direction_delta_degrees": 0.0,
                                                         "max_head_delta_normalized": 0.0,
                                                         "max_tail_delta_normalized": 0.0,
                                                         "calibration_joint_count": 0})
        bucket["joint_count"] += 1
        bucket["max_direction_delta_degrees"] = max(bucket["max_direction_delta_degrees"], item["direction_delta_degrees"])
        bucket["max_head_delta_normalized"] = max(bucket["max_head_delta_normalized"], item["head_delta_normalized"])
        bucket["max_tail_delta_normalized"] = max(bucket["max_tail_delta_normalized"], item["tail_delta_normalized"])
        bucket["calibration_joint_count"] += int(item["calibration_required"])
    scale = comparison.get("scale_diagnostic", {})
    ratio = scale.get("target_to_mhr_height_ratio")
    factor = scale.get("uniform_scale_factor_to_match_mhr_height")
    return {
        "schema_version": 1,
        "status": "LANDMARK_DATASET_READY_FOR_MANUAL_CALIBRATION",
        "source_comparison_status": comparison.get("status"),
        "coordinate_policy": "target and MHR coordinates remain in separate independently normalized frames",
        "landmark_count": len(landmarks),
        "calibration_required_count": sum(x["calibration_required"] for x in landmarks),
        "regions": regions,
        "scale_diagnostic": {"target_to_mhr_height_ratio": ratio, "candidate_uniform_factor": factor,
                             "applied": False},
        "landmarks": landmarks,
        "safety": {"source_meshes_modified": False, "armatures_modified": False,
                   "bind_matrices_modified": False, "skin_weights_modified": False,
                   "automatic_transform_applied": False, "production_retarget_authorized": False},
        "limitations": [
            "Coordinates are independently normalized and must not be overlaid as world-space positions.",
            "The dataset is a calibration reference, not a retarget solution.",
            "The candidate global scale is diagnostic only and is never applied.",
            "Manual calibration must occur on a disposable duplicate, followed by deformation and symmetry tests.",
        ],
    }

def write_csv(report: dict, path: Path) -> None:
    fields = ["joint", "region", "target_head", "target_tail", "mhr_head", "mhr_tail",
              "direction_delta_degrees", "head_delta_normalized", "tail_delta_normalized", "calibration_required"]
    with path.open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=fields)
        writer.writeheader()
        for item in report["landmarks"]:
            writer.writerow({"joint": item["joint"], "region": item["region"],
                "target_head": json.dumps(item["target"]["head"]), "target_tail": json.dumps(item["target"]["tail"]),
                "mhr_head": json.dumps(item["mhr"]["head"]), "mhr_tail": json.dumps(item["mhr"]["tail"]),
                "direction_delta_degrees": item["direction_delta_degrees"],
                "head_delta_normalized": item["head_delta_normalized"],
                "tail_delta_normalized": item["tail_delta_normalized"],
                "calibration_required": item["calibration_required"]})

def main():
    p = argparse.ArgumentParser()
    p.add_argument("--comparison", type=Path, required=True)
    p.add_argument("--json", type=Path, required=True)
    p.add_argument("--csv", type=Path, required=True)
    a = p.parse_args()
    report = build_dataset(json.loads(a.comparison.read_text(encoding="utf-8")))
    a.json.parent.mkdir(parents=True, exist_ok=True)
    a.csv.parent.mkdir(parents=True, exist_ok=True)
    a.json.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    write_csv(report, a.csv)
    print(json.dumps({"status": report["status"], "landmarks": report["landmark_count"],
                      "calibration_required": report["calibration_required_count"],
                      "transforms_applied": False, "weights_modified": False}))

if __name__ == "__main__": main()
