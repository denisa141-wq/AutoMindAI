#!/usr/bin/env python3
"""Fail-closed production readiness gate for the AutoMindAI avatar.

The procedural GLB is a rig/animation fallback. It must not be represented as a
photorealistic production character until licensed source assets and visual
acceptance reviews are supplied.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path


def validate_readiness(profile: dict, repository_root: Path) -> list[str]:
    errors: list[str] = []
    profile_id = profile.get("profile_id")
    if profile.get("identity_lock") is not True:
        errors.append("identity_lock must be true")
    if not isinstance(profile_id, str) or not profile_id.strip():
        errors.append("profile_id must be a non-empty string")

    visual_target = profile.get("visual_target")
    if not isinstance(visual_target, str) or not all(
        term in visual_target.lower() for term in ("photorealistic", "adult female")
    ):
        errors.append("visual_target must describe a photorealistic adult female digital human")

    shared = profile.get("shared_identity", {})
    expected_colors = {
        ("eyes", "color_hex_srgb"): "#8FAFC4",
        ("eyebrows", "color_hex_srgb"): "#777985",
        ("hair", "hex_srgb"): "#C2C7CF",
        ("hair", "root_hex_srgb"): "#777E89",
    }
    for (section, field), expected in expected_colors.items():
        actual = shared.get(section, {}).get(field)
        if actual != expected:
            errors.append(f"shared_identity.{section}.{field} must be {expected}")

    renderers = profile.get("renderers", {})
    for renderer_name in ("metahuman", "custom"):
        renderer = renderers.get(renderer_name, {})
        source = renderer.get("source_asset")
        if renderer.get("identity_profile_id") != profile_id:
            errors.append(f"{renderer_name}: identity_profile_id must match profile_id")
        if not isinstance(source, str) or not source.strip():
            errors.append(f"{renderer_name}: source_asset is not configured")
        else:
            source_path = (repository_root / source).resolve()
            try:
                source_path.relative_to(repository_root.resolve())
            except ValueError:
                errors.append(f"{renderer_name}: source_asset must stay inside the repository")
            else:
                if not source_path.is_file():
                    errors.append(f"{renderer_name}: source_asset does not exist: {source}")

    status = profile.get("status", {})
    for flag in (
        "metahuman_visual_match_verified",
        "custom_visual_match_verified",
        "side_by_side_render_verified",
    ):
        if status.get(flag) is not True:
            errors.append(f"visual acceptance is incomplete: {flag} must be true")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--profile", type=Path, default=Path("assets/avatar_identity_profile.json"))
    parser.add_argument("--require-production", action="store_true",
                        help="return non-zero unless all production assets and visual approvals exist")
    args = parser.parse_args()
    profile_path = args.profile.resolve()
    try:
        profile = json.loads(profile_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        print(f"ERROR: cannot read avatar identity profile: {exc}")
        return 2

    errors = validate_readiness(profile, profile_path.parent.parent)
    if errors:
        print("AVATAR STATUS: PROCEDURAL / NOT PRODUCTION-READY")
        for error in errors:
            print(f"- {error}")
        if args.require_production:
            return 2
        print("INFO: this is an expected gate until licensed source assets and visual approvals are added.")
        return 0

    print("AVATAR STATUS: PRODUCTION ASSET AND VISUAL ACCEPTANCE VERIFIED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
