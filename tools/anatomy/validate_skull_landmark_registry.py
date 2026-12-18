#!/usr/bin/env python3
"""Validate the skull landmark registry without inferring anatomy or coordinates."""
from __future__ import annotations

import json
from pathlib import Path

REQUIRED_IDS = {
    "nasion", "bregma", "basion",
    "left_mandibular_condyle", "right_mandibular_condyle",
    "left_temporal_articular_surface", "right_temporal_articular_surface",
}
REQUIRED_POLICY = {
    "allow_scale_fit": False,
    "allow_nonrigid_fit": False,
    "allow_source_mesh_mutation": False,
    "allow_mhr_rig_or_weight_changes": False,
    "infer_from_bounds": False,
    "infer_left_right_from_raw_x": False,
}


def validate_registry(data: dict) -> list[str]:
    errors: list[str] = []
    if data.get("schema") != "automindai.skull_landmark_registry" or data.get("schema_version") != 1:
        errors.append("unsupported registry schema")
    frame = data.get("coordinate_frame", {})
    for key in ("units", "axis_orientation", "handedness", "origin"):
        if frame.get(key) != "UNKNOWN":
            errors.append(f"{key} must remain UNKNOWN until source evidence is reviewed")
    policy = data.get("policy", {})
    for key, expected in REQUIRED_POLICY.items():
        if policy.get(key) is not expected:
            errors.append(f"unsafe or missing policy gate: {key}")
    landmarks = data.get("landmarks", [])
    ids = [item.get("id") for item in landmarks]
    if set(ids) != REQUIRED_IDS or len(ids) != len(REQUIRED_IDS):
        errors.append("registry must contain exactly the seven required unique landmarks")
    for item in landmarks:
        if item.get("status") == "NOT_IDENTIFIED" and item.get("coordinate") is not None:
            errors.append(f"{item.get('id')}: unidentified landmark cannot contain coordinates")
        if item.get("coordinate") is not None:
            point = item["coordinate"]
            if not isinstance(point, list) or len(point) != 3 or not all(isinstance(v, (int, float)) for v in point):
                errors.append(f"{item.get('id')}: coordinate must be a numeric 3-vector")
    if data.get("status") != "LANDMARK_IDENTIFICATION_PENDING":
        errors.append("registry status must remain pending until landmarks are reviewed")
    return errors


def main() -> int:
    path = Path(__file__).resolve().parents[2] / "assets" / "skull_landmark_registry.v1.json"
    data = json.loads(path.read_text(encoding="utf-8"))
    errors = validate_registry(data)
    if errors:
        print("\n".join(errors))
        return 1
    print("Skull landmark registry is structurally valid; no anatomical landmark is marked reviewed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
