"""Gate for avatar variants: MHR-126 skeleton, hierarchy, skin weights and asset references.

Passing means "not broken", not "looks better": realism still needs a person.
"""
import argparse
import json
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MAX_INFLUENCES, TOLERANCE, MAX_ERRORS = 8, 1e-3, 50


def load(path):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def catalog_names(root=ROOT) -> set[str]:
    catalog = load(root / "assets/mhr_126_bone_catalog_ru.json")
    names = [bone["name"] for bone in catalog["bones"]]
    if len(names) != 126 or len(set(names)) != 126 or catalog["expected_bone_count"] != 126:
        raise ValueError("the bone catalog does not describe 126 unique bones")
    return set(names)


def check_assets(root=ROOT) -> list[str]:
    """Every bone named by a project asset must exist in MHR-126."""
    names, errors = catalog_names(root), []

    def need(source, bone):
        if bone not in names:
            errors.append(f"{source}: unknown bone {bone!r}")

    for muscle in load(root / "assets/mhr_126_muscle_bindings.json")["muscles"]:
        for bone in muscle["segment_bones"]:
            need(f"muscle {muscle['id']}", bone)
    for entry in load(root / "assets/mhr_126_surface_calibration_queue.json")["entries"]:
        for bone in entry["segment_bones"]:
            need(f"calibration {entry['id']}", bone)
    for mapping in load(root / "assets/mhr_skeleton_mapping_v1.json")["mappings"]:
        need(f"mapping {mapping['target_joint']}", mapping["source_bone"])
    for bone in load(root / "assets/anatomical_auxiliary_bones_v1.json")["bones"]:
        for anchor in bone["mhr_anchor_candidates"]:
            need(f"auxiliary {bone['id']}", anchor)
    return errors


def check_rig(rig: dict, names: set[str], baseline: dict | None = None) -> list[str]:
    """rig = {"bones": [{"name", "parent"}], "weights": [[[bone, weight], ...] per vertex]}"""
    errors = []
    bones = rig.get("bones", [])
    parents = {bone["name"]: bone.get("parent") for bone in bones}
    if len(bones) != len(parents):
        errors.append("duplicate bone names")
    if set(parents) != names:
        errors.append(f"not MHR-126: missing {sorted(names - set(parents))[:5]}, extra {sorted(set(parents) - names)[:5]}")
    if sum(parent is None for parent in parents.values()) != 1:
        errors.append("there must be exactly one root bone")
    for name in parents:
        seen, current = set(), name
        while current is not None:
            if current in seen or current not in parents:
                errors.append(f"broken parent chain at {name}")
                break
            seen.add(current)
            current = parents[current]
    weights = rig.get("weights", [])
    if not weights:
        errors.append("no skin weights")
    for index, vertex in enumerate(weights):
        bad = None
        values = [weight for _, weight in vertex]
        if not vertex or len(vertex) > MAX_INFLUENCES:
            bad = f"{len(vertex)} influences"
        elif any(bone not in names for bone, _ in vertex) or len({bone for bone, _ in vertex}) != len(vertex):
            bad = "unknown or repeated bone"
        elif not all(isinstance(w, (int, float)) and math.isfinite(w) and w >= 0 for w in values):
            bad = "invalid weight"
        elif abs(sum(values) - 1) > TOLERANCE:
            bad = f"weights sum to {sum(values):.4f}"
        if bad:
            errors.append(f"vertex {index}: {bad}")
            if len(errors) >= MAX_ERRORS:
                break
    if baseline:
        before = {bone["name"]: bone.get("parent") for bone in baseline["bones"]}
        moved = sorted(name for name in before if name in parents and before[name] != parents[name])
        if moved:
            errors.append(f"hierarchy changed: {moved[:5]}")
        if len(baseline["weights"]) != len(weights):
            errors.append(f"vertex count changed {len(baseline['weights'])} -> {len(weights)}: "
                          "skin weights are not transferable automatically")
    return errors[:MAX_ERRORS]


def weight_change(baseline: dict, candidate: dict) -> dict:
    """How much a variant differs, so a person knows where to look. Same topology only."""
    changed, per_bone = 0, {}
    for old, new in zip(baseline["weights"], candidate["weights"], strict=True):
        a, b = dict(old), dict(new)
        deltas = {bone: abs(a.get(bone, 0) - b.get(bone, 0)) for bone in a.keys() | b.keys()}
        if max(deltas.values(), default=0) > TOLERANCE:
            changed += 1
            for bone, delta in deltas.items():
                per_bone[bone] = per_bone.get(bone, 0) + delta
    top = sorted(per_bone.items(), key=lambda item: -item[1])[:10]
    return {"changed_vertices": changed, "total_vertices": len(baseline["weights"]),
            "most_affected_bones": [bone for bone, delta in top if delta > 0]}


def main(argv=None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("rig", nargs="?", help="exported variant (JSON)")
    parser.add_argument("--baseline", help="exported current rig (JSON)")
    args = parser.parse_args(argv)
    try:
        errors = check_assets()
        if args.rig:
            rig, baseline = load(args.rig), load(args.baseline) if args.baseline else None
            errors += check_rig(rig, catalog_names(), baseline)
            if baseline and not errors:
                print(json.dumps(weight_change(baseline, rig), ensure_ascii=False, indent=2))
    except (OSError, ValueError, KeyError, TypeError) as error:
        errors = [f"cannot read data: {error}"]
    for line in errors:
        print("ERROR:", line)
    print("FAILED" if errors else "OK")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
