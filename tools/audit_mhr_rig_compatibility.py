"""Compare imported Meta MHR FBX rig against the preserved AutoMindAI rig contract."""
from __future__ import annotations
import argparse
import json
from pathlib import Path


ALIASES = {
    "Head": ["c_head"],
    "Neck_01": ["c_neck"],
    "Eye.L": ["l_eye"],
    "Eye.R": ["r_eye"],
    "Jaw": ["c_jaw"],
    "UpperArm.L": ["l_uparm"],
    "UpperArm.R": ["r_uparm"],
    "Forearm.L": ["l_lowarm"],
    "Forearm.R": ["r_lowarm"],
    "Hand.L": ["l_wrist"],
    "Hand.R": ["r_wrist"],
    "Thumb.L.01": ["l_thumb1"],
    "Thumb.L.02": ["l_thumb2"],
    "Thumb.R.01": ["r_thumb1"],
    "Thumb.R.02": ["r_thumb2"],
    "Thigh.L": ["l_upleg"],
    "Thigh.R": ["r_upleg"],
    "Shin.L": ["l_lowleg"],
    "Shin.R": ["r_lowleg"],
    "Foot.L": ["l_foot"],
    "Foot.R": ["r_foot"],
    "Toe.L": ["l_ball"],
    "Toe.R": ["r_ball"],
    "Finger.Index.L.01": ["l_index1"],
    "Finger.Index.L.02": ["l_index2"],
    "Finger.Index.L.03": ["l_index3"],
    "Finger.Middle.L.01": ["l_middle1"],
    "Finger.Middle.L.02": ["l_middle2"],
    "Finger.Middle.L.03": ["l_middle3"],
    "Finger.Ring.L.01": ["l_ring1"],
    "Finger.Ring.L.02": ["l_ring2"],
    "Finger.Ring.L.03": ["l_ring3"],
    "Finger.Pinky.L.01": ["l_pinky0"],
    "Finger.Pinky.L.02": ["l_pinky1"],
    "Finger.Pinky.L.03": ["l_pinky2"],
    "Finger.Index.R.01": ["r_index1"],
    "Finger.Index.R.02": ["r_index2"],
    "Finger.Index.R.03": ["r_index3"],
    "Finger.Middle.R.01": ["r_middle1"],
    "Finger.Middle.R.02": ["r_middle2"],
    "Finger.Middle.R.03": ["r_middle3"],
    "Finger.Ring.R.01": ["r_ring1"],
    "Finger.Ring.R.02": ["r_ring2"],
    "Finger.Ring.R.03": ["r_ring3"],
    "Finger.Pinky.R.01": ["r_pinky0"],
    "Finger.Pinky.R.02": ["r_pinky1"],
    "Finger.Pinky.R.03": ["r_pinky2"],
}
HAIR_PREFIX = "Hair."


def read_json(path: Path):
    return json.loads(path.read_text(encoding="utf-8"))


def audit(summary_path: Path, manifest_path: Path, expression_map_path: Path) -> dict:
    summary = read_json(summary_path)
    manifest = read_json(manifest_path)
    expression_map = read_json(expression_map_path)
    lods = summary.get("lod_reports", [])
    if len(lods) != 7:
        raise ValueError(f"Expected 7 LOD reports, got {len(lods)}")
    bone_sets = []
    vertex_group_sets = []
    shape_key_sets = []
    for row in lods:
        rigs = row.get("armatures", [])
        if len(rigs) != 1:
            raise ValueError(f"LOD {row.get('lod')} must contain exactly one armature")
        bone_sets.append(set(rigs[0].get("bones", [])))
        meshes = row.get("meshes", [])
        if len(meshes) != 1:
            raise ValueError(f"LOD {row.get('lod')} must contain exactly one mesh")
        vertex_group_sets.append(set(meshes[0].get("vertex_group_names", [])))
        shape_key_sets.append(set(meshes[0].get("shape_keys", [])))
    reference_bones = bone_sets[0]
    consistent_bones = all(names == reference_bones for names in bone_sets)
    required = manifest.get("required_joints", [])
    joint_matches = {}
    for semantic in required:
        aliases = ALIASES.get(semantic, [semantic])
        matches = sorted(set(aliases) & reference_bones)
        is_hair = semantic.startswith(HAIR_PREFIX)
        joint_matches[semantic] = {
            "mhr_bone": matches[0] if len(matches) == 1 else None,
            "status": "MATCHED" if len(matches) == 1 else (
                "PRESERVE_SECONDARY" if is_hair and not matches else
                "AMBIGUOUS" if matches else "MISSING"
            ),
            "candidates": matches,
        }
    mapped_targets = set(expression_map.get("channels", {}))
    expression_matches = {
        target: target in mapped_targets
        for target in manifest.get("required_morph_targets", [])
    }
    hair_required = [name for name in required if name.startswith(HAIR_PREFIX)]
    body_required = [name for name in required if not name.startswith(HAIR_PREFIX)]
    hair_present = sorted(set(hair_required) & reference_bones)
    node_required = manifest.get("required_nodes", [])
    node_matches = {name: name in reference_bones for name in node_required}
    body_joints_ok = all(joint_matches[name]["status"] == "MATCHED" for name in body_required)
    expressions_ok = all(expression_matches.values())
    result = {
        "schema_version": 1,
        "source": "Meta MHR v1.0.1 FBX imported by Blender CI",
        "blender_version": summary.get("blender_version"),
        "lod_count": len(lods),
        "lod_bone_counts": summary.get("bone_counts", {}),
        "bone_names_consistent_across_lods": consistent_bones,
        "mhr_bone_count": len(reference_bones),
        "mesh_vertex_group_counts": {
            str(row["lod"]): len(vertex_group_sets[i]) for i, row in enumerate(lods)
        },
        "mesh_shape_key_counts": {
            str(row["lod"]): len(shape_key_sets[i]) for i, row in enumerate(lods)
        },
        "required_joint_mapping": joint_matches,
        "body_joint_match_count": sum(joint_matches[name]["status"] == "MATCHED" for name in body_required),
        "body_joint_total": len(body_required),
        "hair_rig": {
            "required_hair_joint_count": len(hair_required),
            "present_in_mhr": hair_present,
            "preserve_as_secondary_in_automindai": [name for name in hair_required if name not in hair_present],
            "policy": "Keep AutoMindAI hair rig as a secondary rig; missing hair joints are not MHR body-rig failures.",
        },
        "required_node_mapping": node_matches,
        "expression_contract": {
            "required_targets": expression_matches,
            "mapped_target_count": sum(expression_matches.values()),
            "required_target_count": len(expression_matches),
            "mapping_source_count": expression_map.get("source_expression_count"),
            "note": "Coefficient mapping is separate from FBX shape keys; tongue controls are not claimed mapped unless explicitly present in the expression map.",
        },
        "preservation": {
            "source_manifest_modified": False,
            "automatic_bone_renaming": False,
            "automatic_skeleton_replacement": False,
        },
        "status": "PASS_BODY_RIG_BASELINE" if consistent_bones and body_joints_ok and expressions_ok else "REVIEW_REQUIRED",
        "limitations": [
            "This is semantic name/contract matching, not a bind-pose or anatomical transform equivalence test.",
            "Vertex weights must be checked for normalization, influence count, and deformation under representative poses.",
            "MHR corrective deformation and 72 expression coefficients require runtime validation.",
            "Missing hair bones are retained as an AutoMindAI secondary-rig responsibility.",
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
        "body_joint_matches": result["body_joint_match_count"],
        "body_joint_total": result["body_joint_total"],
        "expression_matches": result["expression_contract"]["mapped_target_count"],
        "expression_total": result["expression_contract"]["required_target_count"],
    }))
    return 0 if result["status"] == "PASS_BODY_RIG_BASELINE" else 2


if __name__ == "__main__":
    raise SystemExit(main())
