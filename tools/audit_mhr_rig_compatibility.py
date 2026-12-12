"""Compare imported Meta MHR FBX rig against the preserved AutoMindAI rig contract."""
from __future__ import annotations
import argparse
import json
from pathlib import Path


ALIASES = {
    "Head": ["c_head"],
    "Neck": ["c_neck"],
    "Eye.L": ["l_eye"],
    "Eye.R": ["r_eye"],
}
SECONDARY_HAIR = ["Hair.Front.01", "Hair.Front.02", "Hair.Side.L.01", "Hair.Side.R.01"]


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
        joint_matches[semantic] = {
            "mhr_bone": matches[0] if len(matches) == 1 else None,
            "status": "MATCHED" if len(matches) == 1 else ("AMBIGUOUS" if matches else "MISSING"),
            "candidates": matches,
        }
    mapped_targets = set(expression_map.get("channels", {}))
    expression_matches = {
        target: target in mapped_targets
        for target in manifest.get("required_morph_targets", [])
    }
    hair_present = sorted(set(SECONDARY_HAIR) & reference_bones)
    all_required_semantic = all(v["status"] == "MATCHED" for v in joint_matches.values())
    all_required_expressions = all(expression_matches.values())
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
        "required_joint_match_count": sum(v["status"] == "MATCHED" for v in joint_matches.values()),
        "required_joint_total": len(required),
        "secondary_hair_rig": {
            "present_in_mhr": hair_present,
            "preserve_from_automindai": [name for name in SECONDARY_HAIR if name not in hair_present],
            "policy": "Keep AutoMindAI hair rig as a secondary rig; do not mark missing MHR hair joints as a body-rig failure.",
        },
        "expression_contract": {
            "required_targets": expression_matches,
            "mapped_target_count": sum(expression_matches.values()),
            "required_target_count": len(expression_matches),
            "mapping_source_count": expression_map.get("source_expression_count"),
            "note": "These are semantic controls mapped to MHR coefficient indices; they are not proof that FBX shape keys exist.",
        },
        "preservation": {
            "source_manifest_modified": False,
            "automatic_bone_renaming": False,
            "automatic_skeleton_replacement": False,
        },
        "status": "PASS_COMPATIBILITY_BASELINE" if consistent_bones and all_required_semantic and all_required_expressions else "REVIEW_REQUIRED",
        "limitations": [
            "This is semantic name/contract matching, not a bind-pose or anatomical transform equivalence test.",
            "Vertex weights must be checked for normalization, influence count, and deformation under representative poses.",
            "MHR corrective deformation and 72 expression coefficients require runtime validation.",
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
    print(json.dumps({"status": result["status"], "joint_matches": result["required_joint_match_count"], "joint_total": result["required_joint_total"], "expression_matches": result["expression_contract"]["mapped_target_count"]}))
    return 0 if result["status"] == "PASS_COMPATIBILITY_BASELINE" else 2


if __name__ == "__main__":
    raise SystemExit(main())
