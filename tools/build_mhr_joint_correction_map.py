#!/usr/bin/env python3
"""Build a non-destructive per-joint correction map for MHR calibration.

The map expresses measured rest-pose corrections from the legacy comparison
rig into the MHR anatomical frame. It is an authoring aid only: no Blender
objects, bones, meshes, bind matrices, or skin weights are modified.
"""
from __future__ import annotations
import argparse, json, math
from pathlib import Path

EPS = 1e-9

def finite_vec(v):
    return isinstance(v, list) and len(v) == 3 and all(
        isinstance(x, (int, float)) and not isinstance(x, bool) and math.isfinite(x) for x in v)

def dot(a, b): return sum(x*y for x, y in zip(a, b))
def norm(v): return math.sqrt(dot(v, v))
def sub(a, b): return [x-y for x, y in zip(a, b)]
def unit(v):
    n = norm(v)
    if n < EPS: raise ValueError("zero-length direction")
    return [x/n for x in v]
def cross(a, b):
    return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]
def quat_from_to(a, b):
    a, b = unit(a), unit(b)
    d = max(-1.0, min(1.0, dot(a, b)))
    if d < -1.0 + 1e-8:
        axis = cross(a, [1, 0, 0])
        if norm(axis) < EPS: axis = cross(a, [0, 1, 0])
        axis = unit(axis)
        return [0.0, *axis]
    c = cross(a, b)
    q = [1.0+d, *c]
    n = math.sqrt(dot(q, q))
    return [x/n for x in q]

def build_map(report):
    if report.get("schema_version") != 1: raise ValueError("unsupported comparison schema")
    rows = report.get("joint_comparisons")
    if not isinstance(rows, dict) or not rows: raise ValueError("joint_comparisons missing")
    result = {}
    for semantic, row in sorted(rows.items()):
        if row.get("status") != "COMPARED": continue
        target, mhr = row.get("target", {}), row.get("mhr", {})
        for side in (target, mhr):
            for key in ("head_normalized", "tail_normalized", "direction"):
                if not finite_vec(side.get(key)): raise ValueError(f"{semantic}: invalid {key}")
        td, md = unit(target["direction"]), unit(mhr["direction"])
        q = quat_from_to(td, md)
        head_delta = sub(mhr["head_normalized"], target["head_normalized"])
        tail_delta = sub(mhr["tail_normalized"], target["tail_normalized"])
        metrics = [row.get(k) for k in ("bone_direction_angle_degrees",
                   "head_position_delta_normalized", "tail_position_delta_normalized",
                   "length_ratio_target_to_mhr")]
        if not all(isinstance(x, (int, float)) and not isinstance(x, bool) and math.isfinite(x) for x in metrics):
            raise ValueError(f"{semantic}: invalid comparison metrics")
        angle, head_offset, tail_offset, ratio = metrics
        if ratio <= 0: raise ValueError(f"{semantic}: invalid length ratio")
        result[semantic] = {
            "target_bone": row.get("target_bone"), "mhr_bone": row.get("mhr_bone"),
            "parent_relation": row.get("parent_relation"),
            "translation_head_normalized": [round(x, 7) for x in head_delta],
            "translation_tail_normalized": [round(x, 7) for x in tail_delta],
            "direction_rotation_quaternion_wxyz": [round(x, 9) for x in q],
            "direction_delta_degrees": round(angle, 4),
            "head_offset_normalized": round(head_offset, 7),
            "tail_offset_normalized": round(tail_offset, 7),
            "target_to_mhr_length_scale": round(1.0/ratio, 7),
            "action": "CALIBRATE_ON_DISPOSABLE_COPY" if max(head_offset, tail_offset) > 0.03 or angle > 15 else "WITHIN_PREFLIGHT_TOLERANCE",
        }
    if len(result) != int(report.get("mapped_joint_count", -1)):
        raise ValueError("mapped_joint_count does not match valid comparison rows")
    return {
        "schema_version": 1, "status": "NON_DESTRUCTIVE_CORRECTION_MAP",
        "source_comparison_status": report.get("status"), "mapped_joint_count": len(result),
        "coordinate_space": "independently normalized right-handed anatomical frames",
        "corrections": result,
        "safety": {"applied": False, "source_meshes_modified": False, "armatures_modified": False,
                   "bind_matrices_modified": False, "skin_weights_modified": False,
                   "production_retarget_authorized": False},
        "limitations": [
            "Quaternion aligns head-to-tail direction only; it does not solve bone roll or local joint axes.",
            "Translations are normalized-frame landmark deltas, not Blender world-space offsets.",
            "Length scale is diagnostic and must not be applied globally or to source geometry.",
            "Use the map to author a disposable calibration copy, then validate mesh deformation and symmetry.",
        ],
    }

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--comparison", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    report = build_map(json.loads(args.comparison.read_text(encoding="utf-8")))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"status": report["status"], "mapped": report["mapped_joint_count"],
                      "applied": False, "weights_modified": False}))

if __name__ == "__main__": main()
