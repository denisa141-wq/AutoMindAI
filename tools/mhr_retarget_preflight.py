#!/usr/bin/env python3
"""Build a conservative MHR-to-avatar retarget readiness report.

This is deliberately a preflight gate, not a skin-weight transfer. It prevents
unsafe transfer while rest-pose, parent-chain, or scale differences remain.
"""
from __future__ import annotations
import argparse
import json
import math
from pathlib import Path


def build_report(source: dict, max_angle: float = 15.0,
                 max_position_delta: float = 0.03,
                 max_scale_deviation: float = 0.05) -> dict:
    comparisons = source.get("joint_comparisons", {})
    blockers: list[dict] = []
    compared = 0
    if not isinstance(comparisons, dict) or not comparisons:
        blockers.append({"reason": "no_joint_comparisons"})
        comparisons = {}
    for target_name, row in comparisons.items():
        if row.get("status") != "COMPARED":
            blockers.append({"joint": target_name, "reason": "joint_not_compared"})
            continue
        compared += 1
        angle = row.get("bone_direction_angle_degrees")
        if (not isinstance(angle, (int, float)) or isinstance(angle, bool)
                or not math.isfinite(angle) or angle < 0 or angle > max_angle):
            blockers.append({"joint": target_name, "reason": "bone_direction_out_of_tolerance",
                             "value": angle, "limit": max_angle})
        for key in ("head_position_delta_normalized", "tail_position_delta_normalized"):
            value = row.get(key)
            if (not isinstance(value, (int, float)) or isinstance(value, bool)
                    or not math.isfinite(value) or value < 0 or value > max_position_delta):
                blockers.append({"joint": target_name, "reason": key + "_out_of_tolerance",
                                 "value": value, "limit": max_position_delta})
        if row.get("parent_relation") != "MATCH":
            blockers.append({"joint": target_name, "reason": "parent_chain_mismatch",
                             "value": row.get("parent_relation")})
    scale = source.get("scale_diagnostic", {})
    ratio = scale.get("target_to_mhr_height_ratio")
    if (not isinstance(ratio, (int, float)) or isinstance(ratio, bool)
            or not math.isfinite(ratio) or ratio <= 0
            or abs(ratio - 1.0) > max_scale_deviation):
        blockers.append({"reason": "global_scale_mismatch", "value": ratio,
                         "max_deviation": max_scale_deviation})
    deferred = source.get("deferred_joint_mappings", {})
    for name in sorted(deferred):
        blockers.append({"joint": name, "reason": "deferred_multi_joint_chain"})
    if source.get("status") != "PASS":
        blockers.append({"reason": "source_transform_audit_not_pass"})
    return {
        "schema_version": 1,
        "status": "BLOCKED" if blockers else "READY_FOR_STAGED_WEIGHT_TRANSFER",
        "transfer_performed": False,
        "source_audit_status": source.get("status"),
        "compared_joint_count": compared,
        "blocker_count": len(blockers),
        "blockers": blockers,
        "thresholds": {
            "max_bone_direction_angle_degrees": max_angle,
            "max_normalized_head_or_tail_delta": max_position_delta,
            "max_global_scale_deviation": max_scale_deviation
        },
        "safety_policy": [
            "Never modify the source MHR FBX, canonical 126-bone rig, or legacy avatar.",
            "Do not transfer weights unless every mapped joint passes rest-pose and parent-chain gates.",
            "Resolve deferred finger and foot chains explicitly; do not map them by array index.",
            "A READY result permits a separate staged transfer job; it does not claim that transfer occurred."
        ]
    }


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    source = json.loads(args.input.read_text(encoding="utf-8"))
    report = build_report(source)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({k: report[k] for k in
                      ("status", "compared_joint_count", "blocker_count", "transfer_performed")}))
    # BLOCKED is an expected engineering state, not a CI failure.
    

if __name__ == "__main__":
    main()
