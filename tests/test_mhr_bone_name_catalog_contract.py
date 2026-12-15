#!/usr/bin/env python3
"""Validate the canonical MHR-126 bone catalog and coarse muscle registry."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
catalog = json.loads((ROOT / "assets/mhr_126_bone_catalog_ru.json").read_text(encoding="utf-8"))
registry = json.loads((ROOT / "assets/mhr_126_muscle_bindings.json").read_text(encoding="utf-8"))

bones = catalog.get("bones")
assert catalog.get("expected_bone_count") == 126, "catalog expected_bone_count must remain 126"
assert isinstance(bones, list) and len(bones) == 126, "catalog must contain exactly 126 bones"
indices = [bone.get("index") for bone in bones]
names = [bone.get("name") for bone in bones]
assert indices == list(range(126)), "bone indices must be unique and contiguous from 0 to 125"
assert all(isinstance(name, str) and name for name in names), "every canonical bone needs a non-empty name"
assert len(set(names)) == 126, "canonical bone names must be unique"

canonical_names = set(names)
muscles = registry.get("muscles")
assert registry.get("expected_bone_count") == 126, "muscle registry must target MHR-126"
assert isinstance(muscles, list) and len(muscles) == registry.get("entry_count"), "registry entry_count mismatch"
assert registry.get("status") == "COARSE_SEGMENT_PROXY_ONLY", "registry must remain metadata-only"

unresolved = []
for muscle in muscles:
    muscle_id = muscle.get("id", "<missing-id>")
    segments = muscle.get("segment_bones")
    assert isinstance(segments, list) and segments, f"{muscle_id}: segment_bones must be non-empty"
    for name in segments:
        if name not in canonical_names:
            unresolved.append((muscle_id, name))

assert not unresolved, f"registry references unknown MHR bones: {unresolved}"
assert all(m.get("landmark_status") == "coordinates_pending_surface_landmark_review" for m in muscles), (
    "coarse registry entries must not claim calibrated surface landmarks"
)
print(f"PASS: {len(bones)} canonical MHR bones; {len(muscles)} coarse muscle entries; all segment references resolve.")
