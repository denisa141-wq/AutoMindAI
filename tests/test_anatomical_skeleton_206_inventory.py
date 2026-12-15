#!/usr/bin/env python3
"""Validate the 206-instance reference inventory without accepting production geometry."""
import json
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
data = json.loads((ROOT / "assets/anatomical_skeleton_206_inventory_v1.json").read_text(encoding="utf-8"))
bones = data["bones"]
assert data["expected_adult_bone_instances"] == 206
assert len(bones) == 206
ids = [b["bone_instance_id"] for b in bones]
assert len(set(ids)) == 206
assert all(b["fma_id"].startswith("FMA") for b in bones)
assert Counter(b["side"] for b in bones) == {"midline": 36, "left": 85, "right": 85}
assert sum(b["source"] == "ecorche_bodyparts3d_bone_mesh" for b in bones) == 198
assert sum(b["source"] == "bodyparts3d_4_0_supplement_candidate" for b in bones) == 8
assert all(b["geometry_status"] != "PRODUCTION_READY" for b in bones)
assert all(b["mhr_joint_mapping"] is None for b in bones)
assert data["reference_extras"]["teeth_not_counted_as_bones"] == 28
assert data["reference_extras"]["cartilages_not_counted_as_bones"] == 42
assert data["status"] == "REFERENCE_INVENTORY_ONLY_NOT_PRODUCTION_GEOMETRY"
print("PASS: 206 unique FMA+side bone instances catalogued; no production geometry or MHR mapping claimed.")
