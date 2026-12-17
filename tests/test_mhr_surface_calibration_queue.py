#!/usr/bin/env python3
"""Guard the MHR surface calibration queue against false readiness and registry drift."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
registry = json.loads((ROOT / "assets/mhr_126_muscle_bindings.json").read_text(encoding="utf-8"))
queue = json.loads((ROOT / "assets/mhr_126_surface_calibration_queue.json").read_text(encoding="utf-8"))

assert queue["expected_bone_count"] == 126
assert queue["status"] == "SURFACE_CALIBRATION_NOT_STARTED"
assert len(queue["entries"]) == 26
assert len(registry["muscles"]) == 26
assert [e["id"] for e in queue["entries"]] == [m["id"] for m in registry["muscles"]]
for entry, source in zip(queue["entries"], registry["muscles"]):
    assert entry["side"] == source["side"]
    assert entry["segment_bones"] == source["segment_bones"]
    assert entry["status"] == "pending_source_level_anatomical_review"
    for field in (
        "anatomical_origin", "anatomical_insertion",
        "origin_surface_point", "insertion_surface_point",
        "coordinate_frame", "source_reference", "reviewer",
    ):
        assert entry[field] is None, f"{entry['id']}: {field} must remain unset before review"
assert all(m["landmark_status"] == "coordinates_pending_surface_landmark_review" for m in registry["muscles"])
assert registry["status"] == "COARSE_SEGMENT_PROXY_ONLY"
print("PASS: 26 queue entries match the coarse registry; no unreviewed coordinates or deformation readiness.")
