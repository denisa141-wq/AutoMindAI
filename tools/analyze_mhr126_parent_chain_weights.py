#!/usr/bin/env python3
"""Read-only structural analysis of MHR-126 bones with no direct mesh weights."""
from __future__ import annotations
import argparse
import json
from pathlib import Path

EXPECTED_BONES = 126


def analyze(source: dict) -> dict:
    if source.get("status") != "PASS":
        raise ValueError("Source deformation inventory must have status PASS")
    bones = source.get("bones")
    if not isinstance(bones, dict) or len(bones) != EXPECTED_BONES:
        raise ValueError(f"Expected exactly {EXPECTED_BONES} bones")
    if source.get("bone_count") != EXPECTED_BONES:
        raise ValueError("Canonical bone_count mismatch")

    children = {name: [] for name in bones}
    for name, bone in bones.items():
        if not isinstance(bone, dict):
            raise ValueError(f"Invalid bone record for {name!r}")
        parent = bone.get("parent")
        if parent is not None:
            if not isinstance(parent, str) or parent not in bones:
                raise ValueError(f"Unknown parent {parent!r} for {name!r}")
            children[parent].append(name)

    # Validate every component, including weighted and non-deform helper chains.
    state: dict[str, int] = {}  # 0/unseen, 1/on current path, 2/validated
    for start in bones:
        path: list[str] = []
        current: str | None = start
        while current is not None and state.get(current, 0) == 0:
            state[current] = 1
            path.append(current)
            current = bones[current].get("parent")
        if current is not None and state.get(current) == 1:
            raise ValueError(f"Cycle detected in hierarchy at {current!r}")
        for name in path:
            state[name] = 2

    weighted = {
        name for name, bone in bones.items()
        if int(bone.get("influenced_vertices", 0)) > 0
    }

    def get_descendants(start: str) -> list[str]:
        found, active = [], [start]
        while active:
            current = active.pop()
            for child in children[current]:
                found.append(child)
                active.append(child)
        return found

    rows = []
    for name, bone in sorted(bones.items()):
        if not bone.get("use_deform") or int(bone.get("influenced_vertices", 0)) > 0:
            continue
        descendants = get_descendants(name)
        weighted_descendants = [child for child in descendants if child in weighted]
        rows.append({
            "bone": name,
            "parent": bone.get("parent"),
            "direct_children": sorted(children[name]),
            "descendant_count": len(descendants),
            "weighted_descendant_count": len(weighted_descendants),
            "weighted_descendants": sorted(weighted_descendants),
            "structural_class": (
                "ZERO_DIRECT_WEIGHT_WITH_WEIGHTED_DESCENDANTS"
                if weighted_descendants else "ZERO_DIRECT_WEIGHT_NO_WEIGHTED_DESCENDANTS"
            ),
            "anatomical_role_inferred": False,
            "recommended_action": "Review source-rig intent and mesh/LOD ownership; do not generate weights.",
        })

    weighted_parent = sum(row["weighted_descendant_count"] > 0 for row in rows)
    return {
        "status": "PASS",
        "source": source.get("source"),
        "bone_count": EXPECTED_BONES,
        "read_only": True,
        "source_asset_modified": False,
        "zero_influence_deform_bones": len(rows),
        "zero_direct_weight_with_weighted_descendants": weighted_parent,
        "zero_direct_weight_no_weighted_descendants": len(rows) - weighted_parent,
        "review": rows,
        "policy": "Hierarchy structure is descriptive only; no anatomical roles, missing weights, or corrective weights are inferred or generated.",
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    report = analyze(json.loads(args.input.read_text(encoding="utf-8")))
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"PASS: {report['zero_influence_deform_bones']} zero-influence deform bones; "
          f"{report['zero_direct_weight_with_weighted_descendants']} have weighted descendants")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
