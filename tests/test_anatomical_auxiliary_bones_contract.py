#!/usr/bin/env python3
"""Guard the separate anatomical auxiliary layer from MHR rig drift."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
catalog = json.loads((ROOT / "assets/mhr_126_bone_catalog_ru.json").read_text(encoding="utf-8"))
layer = json.loads((ROOT / "assets/anatomical_auxiliary_bones_v1.json").read_text(encoding="utf-8"))

canonical = {bone["name"] for bone in catalog["bones"]}
assert catalog["expected_bone_count"] == 126
assert len(canonical) == 126
assert layer["canonical_rig"]["bone_count"] == 126
assert layer["canonical_rig"]["immutable"] is True
assert layer["canonical_rig"]["source_bones_modified"] is False
assert layer["canonical_rig"]["skin_weights_modified"] is False
assert layer["canonical_rig"]["bind_pose_modified"] is False

bones = layer["bones"]
assert len(bones) == 8
assert layer["validation"]["expected_auxiliary_bone_count"] == 8
assert len({bone["id"] for bone in bones}) == 8
expected = {"scapula", "radius", "ulna", "fibula"}
assert {bone["anatomical_structure"] for bone in bones} == expected
for structure in expected:
    pair = [bone for bone in bones if bone["anatomical_structure"] == structure]
    assert {bone["side"] for bone in pair} == {"left", "right"}
for bone in bones:
    assert bone["role"] == "auxiliary_anatomical_bone"
    assert bone["review_status"] == "NOT_CALIBRATED"
    assert bone["deformation_enabled"] is False
    assert bone["joint_center_local_m"] is None
    assert bone["head_local_m"] is None
    assert bone["tail_local_m"] is None
    assert bone["orientation_local"] is None
    assert bone["source_reference"] is None
    assert bone["mhr_anchor_candidates"]
    assert set(bone["mhr_anchor_candidates"]) <= canonical
assert layer["status"] == "REFERENCE_ONLY_COORDINATES_PENDING"
assert layer["validation"]["ready_for_runtime"] is False
print("PASS: 8 auxiliary anatomical records; canonical MHR-126 remains immutable; no unreviewed coordinates or deformation.")
