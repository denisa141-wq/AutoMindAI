#!/usr/bin/env python3
"""Ensure the skull attachment remains blocked until jaw calibration is evidenced."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
data = json.loads((ROOT / "assets/skull_mhr126_pose_audit.v1.json").read_text(encoding="utf-8"))
assert data["schema_version"] == 2
assert data["mhr"]["joint_count"] == 126
assert data["mhr"]["modified"] is False
assert data["attachment"]["separate_mesh_objects"] is True
assert data["attachment"]["transforms_calibrated"] is False
assert data["attachment"]["objects_parented"] is False
assert data["attachment"]["rigid_armature_bindings_created"] is False
assert data["attachment"]["binding_mode"] == "none"
assert data["attachment"]["vertex_groups_created"] is False
assert data["attachment"]["armature_modifiers_created"] is False
assert data["attachment"]["meshes_welded"] is False
assert data["attachment"]["skin_weights_transferred"] is False
assert data["diagnostics"]["c_jaw_to_mandible_surface_distance_m"] > 0.05
assert data["diagnostics"]["c_jaw_to_mandible_bounds_distance_m"] > 0.04
assert data["validation"]["mhr_126_immutable_contract"] == "PASS"
assert data["validation"]["neutral_alignment"] == "PENDING_REVIEW"
assert data["validation"]["jaw_pivot_validation"] == "PENDING_REVIEW"
assert data["validation"]["jaw_articulation"] == "PENDING"
assert data["validation"]["production_ready"] is False
assert data["validation"]["visual_views_available"] == ["front", "left", "right", "top"]
assert {"rear", "bottom"}.issubset(set(data["validation"]["required_views_missing"]))
assert data["source_mesh_topology"]["status"] == "EXPORTED_WITH_TOPOLOGY_WARNINGS"
assert data["source_mesh_topology"]["duplicate_faces_removed"] == 1223
assert data["source_mesh_topology"]["degenerate_faces_removed"] == 38
assert data["source_mesh_topology"]["production_ready"] is False
assert data["policy"]["do_not_guess_translation_or_rotation"] is True
assert data["environment"]["workflow_run"] == 49689526002
print("PASS: audit matches current measurement-only scene; MHR-126 is immutable and skull/jaw remain unbound.")
