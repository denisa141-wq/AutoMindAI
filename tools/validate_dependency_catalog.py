#!/usr/bin/env python3
"""Validate the static AutoMindAI dependency catalog without installing anything."""
from __future__ import annotations

import json
import re
import sys
from pathlib import Path
from urllib.parse import urlparse

ROOT = Path(__file__).resolve().parents[1]
CATALOG = ROOT / "assets" / "dependency_catalog.v1.json"
PLATFORMS = {"windows", "linux", "macos", "android", "ios"}
INSTALL_SCOPES = {"application_managed", "application_venv", "user_managed", "embedded"}
VERSION_POLICIES = {"latest_stable_compatible"}


def validate_catalog(data: object) -> list[str]:
    errors: list[str] = []
    if not isinstance(data, dict):
        return ["catalog root must be an object"]

    if data.get("schema_version") != 1:
        errors.append("schema_version must equal 1")
    if data.get("version_policy") not in VERSION_POLICIES:
        errors.append("version_policy must be latest_stable_compatible")

    security = data.get("security_policy")
    if not isinstance(security, dict):
        errors.append("security_policy must be an object")
        security = {}
    required_security = {
        "require_https": True,
        "require_sha256": True,
        "require_authenticode_when_available": True,
        "allow_unlisted_hosts": False,
        "allow_arbitrary_install_scripts": False,
        "allow_downgrade": False,
        "create_desktop_shortcuts": False,
        "create_automindai_desktop_shortcut": False,
        "enable_third_party_startup": False,
    }
    for key, expected in required_security.items():
        if security.get(key) is not expected:
            errors.append(f"security_policy.{key} must be {expected}")
    if security.get("elevation") != "only_when_required_and_user_visible":
        errors.append("security_policy.elevation must be only_when_required_and_user_visible")

    packages = data.get("packages")
    if not isinstance(packages, list) or not packages:
        return errors + ["packages must be a non-empty array"]

    seen_ids: set[str] = set()
    for index, package in enumerate(packages):
        prefix = f"packages[{index}]"
        if not isinstance(package, dict):
            errors.append(f"{prefix} must be an object")
            continue
        package_id = package.get("id")
        if not isinstance(package_id, str) or not package_id.strip():
            errors.append(f"{prefix}.id must be a non-empty string")
        elif package_id in seen_ids:
            errors.append(f"duplicate package id: {package_id}")
        else:
            seen_ids.add(package_id)

        source = package.get("source")
        hosts = package.get("allowed_hosts")
        valid_hosts = (
            isinstance(hosts, list)
            and bool(hosts)
            and all(isinstance(host, str) and host.strip() for host in hosts)
        )
        if not valid_hosts:
            errors.append(f"{prefix}.allowed_hosts must be a non-empty string array")

        if not isinstance(source, str):
            errors.append(f"{prefix}.source must be a URL")
        else:
            try:
                parsed = urlparse(source)
                hostname = parsed.hostname
                port = parsed.port
            except ValueError:
                parsed = None
                hostname = None
                errors.append(f"{prefix}.source is malformed")
            if parsed is not None:
                if parsed.scheme != "https" or not hostname:
                    errors.append(f"{prefix}.source must use HTTPS")
                elif parsed.username is not None or parsed.password is not None:
                    errors.append(f"{prefix}.source must not contain credentials")
                elif parsed.fragment:
                    errors.append(f"{prefix}.source must not contain a fragment")
                elif port not in (None, 443):
                    errors.append(f"{prefix}.source must use the default HTTPS port")
                elif not valid_hosts or hostname.lower() not in {
                    host.lower() for host in hosts
                }:
                    errors.append(f"{prefix}.source host must be explicitly allowlisted")

        model_source = package.get("model_source")
        model_hosts = package.get("model_allowed_hosts")
        if model_source is not None:
            model_hosts_valid = (
                isinstance(model_hosts, list)
                and bool(model_hosts)
                and all(isinstance(host, str) and host.strip() for host in model_hosts)
            )
            if not isinstance(model_source, str):
                errors.append(f"{prefix}.model_source must be a URL")
            else:
                try:
                    parsed_model = urlparse(model_source)
                    model_hostname = parsed_model.hostname
                    model_port = parsed_model.port
                except ValueError:
                    parsed_model = None
                    model_hostname = None
                    errors.append(f"{prefix}.model_source is malformed")
                if parsed_model is not None:
                    if parsed_model.scheme != "https" or not model_hostname:
                        errors.append(f"{prefix}.model_source must use HTTPS")
                    elif parsed_model.username is not None or parsed_model.password is not None:
                        errors.append(f"{prefix}.model_source must not contain credentials")
                    elif parsed_model.fragment:
                        errors.append(f"{prefix}.model_source must not contain a fragment")
                    elif model_port not in (None, 443):
                        errors.append(f"{prefix}.model_source must use the default HTTPS port")
                    elif not model_hosts_valid or model_hostname.lower() not in {
                        host.lower() for host in model_hosts
                    }:
                        errors.append(f"{prefix}.model_source host must be explicitly allowlisted")
            if not isinstance(package.get("model_id"), str) or not package["model_id"].strip():
                errors.append(f"{prefix}.model_id must be a non-empty string")
            if not model_hosts_valid:
                errors.append(f"{prefix}.model_allowed_hosts must be a non-empty string array")

        platforms = package.get("platforms")
        if not isinstance(platforms, list) or not platforms:
            errors.append(f"{prefix}.platforms must be a non-empty array")
        elif any(
            not isinstance(platform, str) or platform not in PLATFORMS
            for platform in platforms
        ):
            errors.append(f"{prefix}.platforms contains an unsupported platform")

        release_resolver = package.get("release_resolver")
        if release_resolver is not None:
            if not isinstance(release_resolver, dict) or release_resolver.get("type") != "github_release":
                errors.append(f"{prefix}.release_resolver must use github_release")
            else:
                repository = release_resolver.get("repository")
                if not isinstance(repository, str) or not re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repository):
                    errors.append(f"{prefix}.release_resolver.repository must be owner/repository")
                max_size = release_resolver.get("max_asset_size_bytes")
                if isinstance(max_size, bool) or not isinstance(max_size, int) or max_size <= 0:
                    errors.append(f"{prefix}.release_resolver.max_asset_size_bytes must be positive")
                asset_hosts = release_resolver.get("asset_allowed_hosts")
                if not isinstance(asset_hosts, list) or not asset_hosts or any(not isinstance(host, str) or not host.strip() for host in asset_hosts):
                    errors.append(f"{prefix}.release_resolver.asset_allowed_hosts must be a non-empty string array")
                patterns = release_resolver.get("asset_patterns")
                if not isinstance(patterns, dict) or not patterns:
                    errors.append(f"{prefix}.release_resolver.asset_patterns must be an object")
                else:
                    pattern_platforms = set(patterns)
                    declared = package.get("platforms")
                    declared_platforms = (
                        set(declared)
                        if isinstance(declared, list)
                        and all(isinstance(item, str) for item in declared)
                        else set()
                    )
                    if declared_platforms != pattern_platforms:
                        errors.append(
                            f"{prefix}.platforms must exactly match release_resolver.asset_patterns platforms"
                        )
                    for platform_name, architectures in patterns.items():
                        if platform_name not in {"windows", "linux", "macos"} or not isinstance(architectures, dict):
                            errors.append(f"{prefix}.release_resolver has invalid platform selectors")
                            continue
                        for architecture, pattern in architectures.items():
                            if architecture not in {"x64", "arm64"} or not isinstance(pattern, str) or not pattern:
                                errors.append(f"{prefix}.release_resolver has invalid architecture selector")
                            else:
                                try:
                                    re.compile(pattern)
                                except re.error:
                                    errors.append(f"{prefix}.release_resolver has malformed asset regex")

        resolver = package.get("resolver")
        if resolver is not None:
            if not isinstance(resolver, dict) or resolver.get("type") != "pypi_json":
                errors.append(f"{prefix}.resolver must use a supported pypi_json type")
            else:
                metadata_url = resolver.get("metadata_url")
                metadata_hosts = resolver.get("metadata_allowed_hosts")
                metadata_hosts_valid = (
                    isinstance(metadata_hosts, list)
                    and bool(metadata_hosts)
                    and all(isinstance(host, str) and host.strip() for host in metadata_hosts)
                )
                if not isinstance(metadata_url, str):
                    errors.append(f"{prefix}.resolver.metadata_url must be a URL")
                else:
                    try:
                        parsed_metadata = urlparse(metadata_url)
                        metadata_hostname = parsed_metadata.hostname
                        metadata_port = parsed_metadata.port
                    except ValueError:
                        parsed_metadata = None
                        metadata_hostname = None
                        errors.append(f"{prefix}.resolver.metadata_url is malformed")
                    if parsed_metadata is not None:
                        if parsed_metadata.scheme != "https" or not metadata_hostname:
                            errors.append(f"{prefix}.resolver.metadata_url must use HTTPS")
                        elif parsed_metadata.username is not None or parsed_metadata.password is not None:
                            errors.append(f"{prefix}.resolver.metadata_url must not contain credentials")
                        elif parsed_metadata.fragment:
                            errors.append(f"{prefix}.resolver.metadata_url must not contain a fragment")
                        elif metadata_port not in (None, 443):
                            errors.append(f"{prefix}.resolver.metadata_url must use the default HTTPS port")
                        elif not metadata_hosts_valid or metadata_hostname.lower() not in {
                            host.lower() for host in metadata_hosts
                        }:
                            errors.append(f"{prefix}.resolver.metadata_url host must be explicitly allowlisted")
                if not isinstance(resolver.get("distribution"), str) or not resolver["distribution"].strip():
                    errors.append(f"{prefix}.resolver.distribution must be a non-empty string")
                if not metadata_hosts_valid:
                    errors.append(f"{prefix}.resolver.metadata_allowed_hosts must be a non-empty string array")

        if package.get("install_scope") not in INSTALL_SCOPES:
            errors.append(f"{prefix}.install_scope is unsupported")
        if package.get("version_resolution") not in VERSION_POLICIES:
            errors.append(f"{prefix}.version_resolution is unsupported")
        if package.get("artifact_integrity") != "sha256_required":
            errors.append(f"{prefix}.artifact_integrity must require SHA-256")
        if package.get("startup") is not False:
            errors.append(f"{prefix}.startup must be false")
        if package.get("desktop_shortcut") is not False:
            errors.append(f"{prefix}.desktop_shortcut must be false")
        if not isinstance(package.get("required"), bool):
            errors.append(f"{prefix}.required must be boolean")
        if not isinstance(package.get("default_enabled"), bool):
            errors.append(f"{prefix}.default_enabled must be boolean")

    return errors


def main() -> int:
    try:
        data = json.loads(CATALOG.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        print(f"dependency catalog unreadable: {exc}", file=sys.stderr)
        return 2

    errors = validate_catalog(data)
    if errors:
        for error in errors:
            print(f"ERROR: {error}", file=sys.stderr)
        return 1
    print(f"Dependency catalog valid: {len(data['packages'])} packages")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
