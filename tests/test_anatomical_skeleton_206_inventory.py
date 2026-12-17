#!/usr/bin/env python3
"""Validate the 206-instance reference inventory without accepting production geometry."""
import json
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
data = json.loads((ROOT / "assets/anatomical_skeleton_206_inventory_v1.json").read_text(encoding="utf-8"))
bones = data["bones"]
assert data["expected_adult_bone_instances"] == 206
assert data["counts"]["ecorche_individual_bone_records"] == 195
assert data["counts"]["ecorche_sternum_components_grouped_into_one_adult_bone"] == 1
assert data["counts"]["bodyparts3d_supplement_candidates"] == 10
assert data["counts"]["source_mesh_objects_before_sternum_grouping"] == 198
assert sum(data["canonical_region_counts"][k] for k in ("skull", "hyoid", "auditory_ossicles", "vertebral_column", "thoracic_cage", "upper_limb_and_girdle", "lower_limb_and_girdle")) == 206
assert len(bones) == 206
ids = [b["bone_instance_id"] for b in bones]
assert len(set(ids)) == 206
assert all(b["fma_id"].startswith("FMA") for b in bones)
assert Counter(b["side"] for b in bones) == {"midline": 34, "left": 86, "right": 86}
assert sum(b["source"] == "ecorche_bodyparts3d_bone_mesh" for b in bones) == 195
sternum = [b for b in bones if b["fma_id"] == "FMA7485"]
assert len(sternum) == 1
assert {x["source_node_name_expected"] for x in sternum[0]["mesh_components"]} == {
    "Manubrium", "Body of sternum", "Xiphoid process"
}
assert sum(b["source"] in {"bodyparts3d_4_0_supplement_candidate", "z_anatomy_bodyparts3d_supplement"} for b in bones) == 10\nassert sum(b["geometry_status"] == "FOUND_IN_Z_ANATOMY_SOURCE_PENDING_CI_EXPORT" for b in bones) == 10\nassert data["sources"]["z_anatomy"]["missing_bone_candidates_found"] == 10
assert all(b["geometry_status"] != "PRODUCTION_READY" for b in bones)
assert all(b["mhr_joint_mapping"] is None for b in bones)
assert data["reference_extras"]["teeth_not_counted_as_bones"] == 28
assert data["reference_extras"]["cartilages_not_counted_as_bones"] == 42
assert data["status"] == "REFERENCE_INVENTORY_206_WITH_ZANATOMY_MISSING_GEOMETRY_FOUND_EXPORT_PENDING"
print("PASS: 206 unique adult bone instances catalogued; 10 missing bones found in pinned Z-Anatomy; geometry remains reference-only.")
