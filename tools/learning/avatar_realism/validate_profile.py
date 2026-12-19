#!/usr/bin/env python3
"""Validate the static Avatar Realism Lab learning contract (stdlib only)."""
from __future__ import annotations

import json
import sys
from pathlib import Path
from typing import Any

REQUIRED_DOMAINS = {
    "anatomy_silhouette", "skin_material", "eyes", "hair_brows",
    "facial_animation", "body_skinning", "muscle_deformation",
    "clothing_contact", "body_motion", "lighting_render", "lod_performance",
}
REQUIRED_EVIDENCE = {
    "baseline_render", "candidate_render", "fixed_camera_lighting_pose",
    "asset_hashes", "license_provenance", "rig_contract_report",
    "skinning_report", "deformation_pose_report", "performance_report",
    "rollback_reference",
}
REQUIRED_FACE_COMPONENTS = {
    "AvatarFaceAnimationComponent", "FaceCurveDriverComponent",
}


def validate_profile(profile: Any, identity_profile: Any = None) -> list[str]:
    errors: list[str] = []
    if not isinstance(profile, dict):
        return ["profile must be a JSON object"]
    if profile.get("schema_version") != 1:
        errors.append("schema_version must equal 1")
    if profile.get("production_dcc") != "Blender 5.3.1":
        errors.append("production_dcc must remain Blender 5.3.1")
    if profile.get("baseline_required") is not True:
        errors.append("baseline_required must be true")
    if profile.get("creator_approval_required_for_promotion") is not True:
        errors.append("creator approval must be required")
    if profile.get("preserve_existing_assets") is not True:
        errors.append("existing avatar assets must be preserved")
    if profile.get("identity_profile_id") != "automindai_female_primary_v1":
        errors.append("identity_profile_id must remain automindai_female_primary_v1")
    if profile.get("identity_lock") is not True:
        errors.append("the existing avatar identity lock must remain enabled")
    if identity_profile is not None:
        if not isinstance(identity_profile, dict):
            errors.append("identity profile must be a JSON object")
        else:
            if identity_profile.get("profile_id") != profile.get("identity_profile_id"):
                errors.append("Avatar Realism Lab must reference the repository's existing identity profile")
            if identity_profile.get("identity_lock") is not True:
                errors.append("repository avatar identity profile must remain locked")

    rig = profile.get("rig_contract")
    if not isinstance(rig, dict):
        errors.append("rig_contract must be an object")
    else:
        if rig.get("authoritative_rig") != "MHR-126":
            errors.append("authoritative rig must remain MHR-126")
        if rig.get("expected_bone_count") != 126:
            errors.append("expected_bone_count must equal 126")
        if rig.get("legacy_rig_bone_count") != 66:
            errors.append("legacy rig inventory must remain 66")
        if rig.get("automatic_cross_rig_weight_transfer") is not False:
            errors.append("automatic cross-rig weight transfer must remain disabled")
        components = rig.get("preserve_face_components")
        if not isinstance(components, list) or not REQUIRED_FACE_COMPONENTS.issubset(components):
            errors.append("existing face animation components must be preserved")

    domains = profile.get("evaluation_domains")
    if not isinstance(domains, list) or not REQUIRED_DOMAINS.issubset(domains):
        errors.append("evaluation_domains is missing required realism domains")
    evidence = profile.get("required_evidence")
    if not isinstance(evidence, list) or not REQUIRED_EVIDENCE.issubset(evidence):
        errors.append("required_evidence is missing mandatory audit evidence")

    promotion = profile.get("promotion_policy")
    if not isinstance(promotion, dict):
        errors.append("promotion_policy must be an object")
    else:
        for key in (
            "automatic_promotion", "requires_creator_approval",
            "reject_if_rig_contract_fails", "reject_if_skinning_regression",
            "reject_if_deformation_regression", "reject_if_asset_provenance_missing",
        ):
            expected = key != "automatic_promotion"
            if promotion.get(key) is not expected:
                errors.append(f"promotion_policy.{key} must be {expected}")
    return errors


def main() -> int:
    path = Path(__file__).with_name("realism_profile.json")
    identity_path = Path(__file__).resolve().parents[3] / "assets" / "avatar_identity_profile.json"
    try:
        profile = json.loads(path.read_text(encoding="utf-8"))
        identity_profile = json.loads(identity_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        print(f"FAIL: cannot read avatar profile: {exc}", file=sys.stderr)
        return 2
    errors = validate_profile(profile, identity_profile)
    if errors:
        for error in errors:
            print(f"FAIL: {error}", file=sys.stderr)
        return 1
    print("PASS: Avatar Realism Lab profile contract")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
