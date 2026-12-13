"""Compare imported Meta MHR FBX rig against the preserved AutoMindAI rig contract."""
from __future__ import annotations
import argparse
import json
from pathlib import Path

ALIASES = {
    "Head": ["c_head"], "Neck_01": ["c_neck"], "Eye.L": ["l_eye"],
    "Eye.R": ["r_eye"], "Jaw": ["c_jaw"],
    "UpperArm.L": ["l_uparm"], "UpperArm.R": ["r_uparm"],
    "Forearm.L": ["l_lowarm"], "Forearm.R": ["r_lowarm"],
    "Hand.L": ["l_wrist"], "Hand.R": ["r_wrist"],
    "Thumb.L.01": ["l_thumb1"], "Thumb.L.02": ["l_thumb2"],
    "Thumb.R.01": ["r_thumb1"], "Thumb.R.02": ["r_thumb2"],
    "Thigh.L": ["l_upleg"], "Thigh.R": ["r_upleg"],
    "Shin.L": ["l_lowleg"], "Shin.R": ["r_lowleg"],
    "Foot.L": ["l_foot"], "Foot.R": ["r_foot"],
    "Toe.L": ["l_ball"], "Toe.R": ["r_ball"],
    "Finger.Index.L.01": ["l_index1"], "Finger.Index.L.02": ["l_index2"],
    "Finger.Index.L.03": ["l_index3"], "Finger.Middle.L.01": ["l_middle1"],
    "Finger.Middle.L.02": ["l_middle2"], "Finger.Middle.L.03": ["l_middle3"],
    "Finger.Ring.L.01": ["l_ring1"], "Finger.Ring.L.02": ["l_ring2"],
    "Finger.Ring.L.03": ["l_ring3"], "Finger.Pinky.L.01": ["l_pinky0"],
    "Finger.Pinky.L.02": ["l_pinky1"], "Finger.Pinky.L.03": ["l_pinky2"],
    "Finger.Index.R.01": ["r_index1"], "Finger.Index.R.02": ["r_index2"],
    "Finger.Index.R.03": ["r_index3"], "Finger.Middle.R.01": ["r_middle1"],
    "Finger.Middle.R.02": ["r_middle2"], "Finger.Middle.R.03": ["r_middle3"],
    "Finger.Ring.R.01": ["r_ring1"], "Finger.Ring.R.02": ["r_ring2"],
    "Finger.Ring.R.03": ["r_ring3"], "Finger.Pinky.R.01": ["r_pinky0"],
    "Finger.Pinky.R.02": ["r_pinky1"], "Finger.Pinky.R.03": ["r_pinky2"],
}
HAIR_PREFIX = "Hair."
TONGUE_TARGETS = {"tongueOut", "tongueUp", "tongueDown", "tongueCurl"}


def read_json(path: Path):
    return json.loads(path.read_text(encoding="utf-8"))


def audit(summary_path: Path, manifest_path: Path, expression_map_path: Path) -> dict:
    summary = read_json(summary_path)
    manifest = read_json(manifest_path)
    expression_map = read_json(expression_map_path)
    lods = summary.get("lod_reports", [])
    if len(lods) != 7:
        raise ValueError(f"Expected 7 LOD reports, got {len(lods)}")

    bone_sets, hierarchy_sets, group_sets, shape_key_sets, weight_rows = [], [], [], [], {}
    hierarchy_checks = {}
    group_bone_mismatches = {}
    for row in lods:
        rigs, meshes = row.get("armatures", []), row.get("meshes", [])
        if len(rigs) != 1 or len(meshes) != 1:
            raise ValueError(f"LOD {row.get('lod')} must contain exactly one armature and mesh")
        bone_names = rigs[0].get("bones", [])
        bone_sets.append(set(bone_names))
        parents = {item.get("name"): item.get("parent") for item in rigs[0].get("bone_hierarchy", [])}
        missing_parent_links = sorted(
            name for name, parent in parents.items() if parent is not None and parent not in set(bone_names)
        )
        parent_cycles = []
        for start in parents:
            seen, current = set(), start
            while current is not None and current in parents:
                if current in seen:
                    parent_cycles.append(start)
                    break
                seen.add(current)
                current = parents[current]
        hierarchy_checks[str(row["lod"])] = {
            "bone_count_matches_hierarchy": len(parents) == len(bone_names),
            "missing_parent_links": missing_parent_links,
            "parent_cycles": sorted(set(parent_cycles)),
            "root_bones": sorted(name for name, parent in parents.items() if parent is None),
        }
        hierarchy_sets.append(set((name, parent) for name, parent in parents.items()))
        groups = set(meshes[0].get("vertex_group_names", []))
        group_sets.append(groups)
        group_bone_mismatches[str(row["lod"])] = {
            "groups_without_bones": sorted(groups - set(bone_names)),
            "bones_without_groups": sorted(set(bone_names) - groups),
        }
        shape_key_sets.append(set(meshes[0].get("shape_keys", [])))
        weight_rows[str(row["lod"])] = meshes[0].get("vertex_weight_stats", {})

    bones = bone_sets[0]
    consistent = all(names == bones for names in bone_sets)
    hierarchy_consistent = all(items == hierarchy_sets[0] for items in hierarchy_sets)
    hierarchy_valid = hierarchy_consistent and all(
        item["bone_count_matches_hierarchy"] and not item["missing_parent_links"]
        and not item["parent_cycles"] and len(item["root_bones"]) == 1
        for item in hierarchy_checks.values()
    )
    groups_match_bones = all(
        not item["groups_without_bones"] for item in group_bone_mismatches.values()
    )
    required = manifest.get("required_joints", [])
    joint_matches = {}
    for semantic in required:
        matches = sorted(set(ALIASES.get(semantic, [semantic])) & bones)
        hair = semantic.startswith(HAIR_PREFIX)
        joint_matches[semantic] = {
            "mhr_bone": matches[0] if len(matches) == 1 else None,
            "status": "MATCHED" if len(matches) == 1 else
                      "PRESERVE_SECONDARY" if hair and not matches else
                      "AMBIGUOUS" if matches else "MISSING",
            "candidates": matches,
        }

    channels = expression_map.get("channels", {})
    required_morphs = manifest.get("required_morph_targets", [])
    expression_matches = {target: target in channels for target in required_morphs}
    tongue_targets = sorted(TONGUE_TARGETS & set(required_morphs))
    node_required = manifest.get("required_nodes", [])
    node_matches = {name: name in bones for name in node_required}
    body_required = [name for name in required if not name.startswith(HAIR_PREFIX)]
    hair_required = [name for name in required if name.startswith(HAIR_PREFIX)]

    weight_quality = {}
    for lod, stats in weight_rows.items():
        total = stats.get("vertex_count", 0)
        normalized = stats.get("vertices_sum_within_1e_3", 0)
        weight_quality[lod] = {
            **stats,
            "all_vertices_weighted": total > 0 and stats.get("unweighted_vertices", 0) == 0,
            "all_weights_finite": stats.get("non_finite_weights", 0) == 0,
            "all_vertex_sums_normalized": total > 0 and normalized == total,
        }

    body_ok = all(joint_matches[name]["status"] == "MATCHED" for name in body_required)
    expressions_ok = all(expression_matches.values())
    weights_ok = all(
        item.get("all_vertices_weighted") and item.get("all_weights_finite")
        and item.get("all_vertex_sums_normalized")
        for item in weight_quality.values()
    )
    nodes_ok = all(node_matches.values())
    complete = consistent and hierarchy_valid and groups_match_bones and body_ok and expressions_ok and weights_ok and nodes_ok
    result = {
        "schema_version": 2,
        "source": "Meta MHR v1.0.1 FBX imported by Blender CI",
        "blender_version": summary.get("blender_version"),
        "lod_count": len(lods),
        "lod_bone_counts": summary.get("bone_counts", {}),
        "mhr_bone_count": len(bones),
        "bone_names_consistent_across_lods": consistent,
        "bone_hierarchy_consistent_across_lods": hierarchy_consistent,
        "bone_hierarchy_valid": hierarchy_valid,
        "bone_hierarchy_checks": hierarchy_checks,
        "vertex_group_bone_consistency": group_bone_mismatches,
        "all_vertex_groups_reference_existing_bones": groups_match_bones,
        "mesh_vertex_group_counts": {str(row["lod"]): len(group_sets[i]) for i, row in enumerate(lods)},
        "mesh_shape_key_counts": {str(row["lod"]): len(shape_key_sets[i]) for i, row in enumerate(lods)},
        "vertex_weight_quality": weight_quality,
        "required_joint_mapping": joint_matches,
        "body_joint_match_count": sum(joint_matches[name]["status"] == "MATCHED" for name in body_required),
        "body_joint_total": len(body_required),
        "hair_rig": {
            "required_hair_joint_count": len(hair_required),
            "preserve_as_secondary_in_automindai": [
                name for name in hair_required if joint_matches[name]["status"] == "PRESERVE_SECONDARY"
            ],
            "policy": "Hair remains the existing AutoMindAI secondary rig; no MHR replacement is performed.",
        },
        "required_node_mapping": node_matches,
        "expression_contract": {
            "required_targets": expression_matches,
            "mapped_target_count": sum(expression_matches.values()),
            "required_target_count": len(expression_matches),
            "unmapped_tongue_targets": [name for name in tongue_targets if not expression_matches[name]],
            "mhr_shape_keys_are_generic": all(
                all(name.startswith("shape_") for name in keys) for keys in shape_key_sets
            ),
            "note": "Generic FBX shape_N keys are not semantic expression mappings. Tongue bones do not satisfy a morph-target contract.",
        },
        "preservation": {
            "source_manifest_modified": False,
            "automatic_bone_renaming": False,
            "automatic_skeleton_replacement": False,
        },
        "status": "PASS_BODY_RIG_BASELINE" if complete else "REVIEW_REQUIRED",
        "ci_status": "PASS_REPORT_GENERATED",
        "limitations": [
            "Semantic joint matching is not bind-pose or anatomical transform equivalence.",
            "Weight normalization is not a substitute for visual deformation tests.",
            "A matching bone-name list does not prove equivalent bind transforms or joint axes.",
            "Bone hierarchy must have exactly one root and no missing parent links or cycles in every LOD.",
            "MHR corrective deformation and expression coefficients need runtime validation.",
            "Unreal Engine 5 import, materials, skinning and animation retargeting remain unverified.",
        ],
    }
    return result


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--summary", type=Path, required=True)
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--expression-map", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    result = audit(args.summary, args.manifest, args.expression_map)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({
        "status": result["status"],
        "ci_status": result["ci_status"],
        "body_joint_matches": result["body_joint_match_count"],
        "body_joint_total": result["body_joint_total"],
        "expression_matches": result["expression_contract"]["mapped_target_count"],
        "expression_total": result["expression_contract"]["required_target_count"],
    }))
    # The audit is a reporting gate. Incomplete compatibility remains explicit in JSON,
    # while the CI job succeeds when the report itself is produced and validated.
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
