#!/usr/bin/env python3
"""Guard the whole-skeleton source audit and immutable MHR contract."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
data = json.loads((ROOT / "assets/full_skeleton_source_candidates_v1.json").read_text(encoding="utf-8"))
assert data["target"]["adult_human_bone_count"] == 206
assert data["canonical_rig"]["bone_count"] == 126
assert data["canonical_rig"]["immutable"] is True
assert data["canonical_rig"]["source_bones_modified"] is False
assert data["canonical_rig"]["bind_pose_modified"] is False
assert data["canonical_rig"]["skin_weights_modified"] is False
assert data["internal_project_state"]["existing_additional_bones_spec"]["listed_additional_object_count"] == 196
assert "six auditory ossicle entries are now listed, but their source geometry has not been downloaded, measured or validated" in data["internal_project_state"]["existing_additional_bones_spec"]["gaps"]
assert data["internal_project_state"]["mhr_legacy_mapping"]["mapped_body_joint_count"] == 47
assert data["internal_project_state"]["mhr_legacy_mapping"]["total_mhr_joints"] == 126
assert data["internal_project_state"]["mhr_legacy_mapping"]["status"] == "mapping_contract_only_transfer_not_yet_performed"
sources = {item["id"]: item for item in data["sources"]}
bonehub = sources["bonehub_visible_human_full_skeleton"]
assert bonehub["subjects"]["female_labels"] == 143
assert bonehub["subjects"]["male_labels"] == 142
assert any("SKULL_CRANIAL_MAXILLA" in item and "SKULL_MANDIBLE" in item for item in bonehub["known_groupings"])
assert any("phalanges grouped by digit" in item for item in bonehub["known_groupings"])
assert "hyoid bone not segmented" in bonehub["known_omissions"]
assert "auditory ossicles not segmented" in bonehub["known_omissions"]
assert sources["user_supplied_skull_stl_pair"]["candidate_dataset_match"]["status"] == "POSSIBLE_MATCH_NOT_CONFIRMED"
ecorche = sources["ecorche_open_skeleton"]
assert ecorche["geometry"]["bones"] == 198
assert ecorche["geometry"]["skull_bones"] == 22
assert ecorche["geometry"]["teeth"] == 28
assert ecorche["geometry"]["cartilages"] == 42
assert ecorche["bone_instances_after_sternum_grouping"] == 196
assert len(ecorche["known_extras_or_groupings"]) == 1
assert len(ecorche["known_missing_from_206_baseline"]) == 10
assert sources["bodyparts3d_4_0"]["supplement_candidate_count"] == 10
assert {item["fma_id"] for item in ecorche["known_missing_from_206_baseline"]} == {"FMA23715", "FMA52749", "FMA52753", "FMA52752", "FMA52751", "FMA20229"}
assert sum(item["side"] == "left" for item in ecorche["known_missing_from_206_baseline"]) == 4
assert sum(item["side"] == "right" for item in ecorche["known_missing_from_206_baseline"]) == 4
assert ecorche["license"] == "CC-BY-SA-4.0"
visible = sources["visible_human_female_denver_dropbox"]
assert visible["coverage"]["bone_geometries_per_subject"] == 28
assert visible["production_ready"] is False
skull = sources["user_supplied_skull_stl_pair"]
assert skull["license"] == "PENDING_EXACT_DERIVATIVE_PROVENANCE"
assert [f["name"] for f in skull["files"]] == ["SKULL_CRANIAL_MAXILLA.stl", "SKULL_MANDIBLE.stl"]
assert [f["size_bytes"] for f in skull["files"]] == [41478484, 3785484]
assert all(len(f["dropbox_content_hash"]) == 64 for f in skull["files"])
assert all(not source["production_ready"] for source in data["sources"])
assert data["policy"]["keep_mhr_126_immutable"] is True
assert data["policy"]["automatic_skin_weight_transfer"] is False
assert data["policy"]["runtime_deformation_enabled"] is False
print("PASS: whole-skeleton sources are catalogued as reference-only; MHR-126 remains immutable.")
