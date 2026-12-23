#!/usr/bin/env python3
"""Build a read-only semantic review queue from an MHR-126 weight inventory."""
from __future__ import annotations
import argparse
import json
from pathlib import Path

EXPECTED_BONES = 126


def build_review(source: dict) -> dict:
    if source.get("status") != "PASS":
        raise ValueError("Source inventory status must be PASS")
    bones = source.get("bones")
    if not isinstance(bones, dict) or len(bones) != EXPECTED_BONES:
        raise ValueError(f"Expected exactly {EXPECTED_BONES} bones")
    if source.get("bone_count") != EXPECTED_BONES:
        raise ValueError("Source bone_count does not match canonical count")

    zero = []
    for name, bone in sorted(bones.items()):
        if bone.get("use_deform") and int(bone.get("influenced_vertices", 0)) == 0:
            zero.append({
                "bone": name,
                "parent": bone.get("parent"),
                "vertex_group_present": bool(bone.get("vertex_group_present")),
                "review_status": "REQUIRES_SEMANTIC_REVIEW",
                "reason": "deform-enabled bone has no positive Skin Weight influence",
                "anatomical_role_inferred": False,
                "recommended_action": "verify source-rig intent and mesh/LOD ownership; do not synthesize weights",
            })

    pairs = []
    for name, bone in sorted(bones.items()):
        if not name.startswith("l_"):
            continue
        counterpart = "r_" + name[2:]
        other = bones.get(counterpart)
        if other is None:
            continue
        lv = int(bone.get("influenced_vertices", 0))
        rv = int(other.get("influenced_vertices", 0))
        lw = float(bone.get("total_weight", 0.0))
        rw = float(other.get("total_weight", 0.0))
        pairs.append({
            "left_bone": name,
            "right_bone": counterpart,
            "left_influenced_vertices": lv,
            "right_influenced_vertices": rv,
            "influenced_vertex_count_delta": abs(lv-rv),
            "left_total_weight": lw,
            "right_total_weight": rw,
            "total_weight_delta": abs(lw-rw),
            "review_status": "REQUIRES_REVIEW" if lv != rv or abs(lw-rw) > 0.01 else "COUNTS_AND_TOTALS_MATCH",
        })

    summary = source.get("summary", {})
    return {
        "status": "PASS",
        "source": source.get("source"),
        "bone_count": EXPECTED_BONES,
        "read_only": True,
        "source_asset_modified": False,
        "zero_influence_deform_bones": len(zero),
        "zero_influence_review_queue": zero,
        "bilateral_pairs_checked": len(pairs),
        "bilateral_pairs_requiring_review": sum(p["review_status"] == "REQUIRES_REVIEW" for p in pairs),
        "bilateral_weight_review": pairs,
        "source_integrity": {
            "vertices_without_positive_influence": summary.get("vertices_without_positive_influence"),
            "non_finite_weights": summary.get("non_finite_weights"),
            "negative_weights": summary.get("negative_weights"),
            "vertex_weight_sum_min": summary.get("vertex_weight_sum_min"),
            "vertex_weight_sum_max": summary.get("vertex_weight_sum_max"),
        },
        "policy": "No anatomical role, attachment, missing weight, or corrective weight is inferred or generated.",
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    source = json.loads(args.input.read_text(encoding="utf-8"))
    report = build_review(source)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"PASS: {report['zero_influence_deform_bones']} bones queued; "
          f"{report['bilateral_pairs_requiring_review']} bilateral pairs require review")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
