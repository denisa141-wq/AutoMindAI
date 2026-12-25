#!/usr/bin/env python3
"""Resolve pinned, digest-verified assets from allowlisted GitHub Releases."""
from __future__ import annotations

import argparse
import json
import re
import sys
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Any
from urllib.parse import quote

from packaging.version import InvalidVersion, Version

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools.dependency_release_resolver import (
    ResolutionError,
    _validate_https_url,
    fetch_json,
)

CATALOG = ROOT / "assets" / "dependency_catalog.v1.json"
API_HOSTS = {"api.github.com"}


@dataclass(frozen=True)
class ResolvedReleaseAsset:
    package_id: str
    repository: str
    version: str
    tag_name: str
    asset_id: int
    filename: str
    url: str
    size_bytes: int
    sha256: str
    content_type: str
    source_host: str


def _stable_version(tag_name: Any) -> Version:
    if not isinstance(tag_name, str) or not tag_name.strip():
        raise ResolutionError("GitHub release tag is missing")
    normalized = tag_name.strip()
    if normalized[:1].lower() == "v":
        normalized = normalized[1:]
    try:
        version = Version(normalized)
    except InvalidVersion as exc:
        raise ResolutionError("Release tag is not a valid version") from exc
    if version.is_prerelease or version.is_devrelease or version.local is not None:
        raise ResolutionError("Prerelease, development and local versions are forbidden")
    return version


def resolve_github_release(package: dict[str, Any], document: dict[str, Any],
                           platform: str, architecture: str) -> ResolvedReleaseAsset:
    package_id = package.get("id")
    config = package.get("release_resolver")
    if not isinstance(package_id, str) or not package_id:
        raise ResolutionError("Catalog package id is missing")
    if not isinstance(config, dict) or config.get("type") != "github_release":
        raise ResolutionError(f"{package_id}: unsupported GitHub release resolver")
    repository = config.get("repository")
    if not isinstance(repository, str) or not re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repository):
        raise ResolutionError("GitHub repository must be an explicit owner/repository pair")
    if not isinstance(document, dict):
        raise ResolutionError("GitHub release metadata root must be an object")
    if document.get("draft") is not False or document.get("prerelease") is not False:
        raise ResolutionError("Draft or prerelease GitHub releases are forbidden")
    version = _stable_version(document.get("tag_name"))
    selectors = config.get("asset_patterns")
    if not isinstance(selectors, dict):
        raise ResolutionError("GitHub asset selectors are missing")
    platform_selectors = selectors.get(platform)
    if not isinstance(platform_selectors, dict):
        raise ResolutionError(f"{package_id}: unsupported platform {platform}")
    pattern = platform_selectors.get(architecture)
    if not isinstance(pattern, str) or not pattern:
        raise ResolutionError(f"{package_id}: unsupported architecture {architecture} on {platform}")
    try:
        matcher = re.compile(pattern)
    except re.error as exc:
        raise ResolutionError("Catalog asset selector is malformed") from exc

    assets = document.get("assets")
    if not isinstance(assets, list):
        raise ResolutionError("GitHub release assets must be an array")
    max_size = config.get("max_asset_size_bytes")
    if isinstance(max_size, bool) or not isinstance(max_size, int) or max_size <= 0:
        raise ResolutionError("A positive maximum asset size is required")

    matches: list[ResolvedReleaseAsset] = []
    for asset in assets:
        if not isinstance(asset, dict) or asset.get("state") != "uploaded":
            continue
        name = asset.get("name")
        if not isinstance(name, str) or matcher.fullmatch(name) is None:
            continue
        asset_id = asset.get("id")
        size = asset.get("size")
        digest = asset.get("digest")
        url = asset.get("browser_download_url")
        content_type = asset.get("content_type")
        if isinstance(asset_id, bool) or not isinstance(asset_id, int) or asset_id <= 0:
            raise ResolutionError("Matched release asset has an invalid id")
        if isinstance(size, bool) or not isinstance(size, int) or size <= 0 or size > max_size:
            raise ResolutionError("Matched release asset size is invalid or exceeds the catalog limit")
        if not isinstance(digest, str) or re.fullmatch(r"sha256:[0-9a-fA-F]{64}", digest) is None:
            raise ResolutionError("Matched release asset has no valid GitHub SHA-256 digest")
        if not isinstance(url, str):
            raise ResolutionError("Matched release asset URL is missing")
        host = _validate_https_url(url, config.get("asset_allowed_hosts", []))
        from urllib.parse import urlparse
        parsed_asset_url = urlparse(url)
        expected_prefix = f"/{repository}/releases/download/{document['tag_name']}/"
        if not parsed_asset_url.path.startswith(expected_prefix) or parsed_asset_url.path.rsplit("/", 1)[-1] != name:
            raise ResolutionError("Release asset URL does not match the configured repository, tag and asset name")
        if not isinstance(content_type, str) or not content_type.strip():
            raise ResolutionError("Matched release asset content type is missing")
        matches.append(ResolvedReleaseAsset(
            package_id=package_id,
            repository=repository,
            version=str(version),
            tag_name=document["tag_name"],
            asset_id=asset_id,
            filename=name,
            url=url,
            size_bytes=size,
            sha256=digest.split(":", 1)[1].lower(),
            content_type=content_type,
            source_host=host,
        ))
    if len(matches) != 1:
        raise ResolutionError(
            f"{package_id}: expected exactly one matching asset, found {len(matches)}"
        )
    return matches[0]


def load_catalog() -> dict[str, Any]:
    try:
        data = json.loads(CATALOG.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise ResolutionError(f"Cannot read dependency catalog: {exc}") from exc
    if not isinstance(data, dict) or not isinstance(data.get("packages"), list):
        raise ResolutionError("Dependency catalog structure is invalid")
    return data


def resolve_package(package_id: str, platform: str, architecture: str) -> ResolvedReleaseAsset:
    package = next((item for item in load_catalog()["packages"]
                    if isinstance(item, dict) and item.get("id") == package_id), None)
    if package is None:
        raise ResolutionError(f"Unknown package id: {package_id}")
    config = package.get("release_resolver")
    if not isinstance(config, dict) or config.get("type") != "github_release":
        raise ResolutionError(f"{package_id}: no GitHub release resolver is configured")
    repository = config.get("repository")
    if not isinstance(repository, str) or not re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repository):
        raise ResolutionError("GitHub repository must be an explicit owner/repository pair")
    endpoint = "https://api.github.com/repos/" + quote(repository, safe="/") + "/releases/latest"
    _validate_https_url(endpoint, API_HOSTS)
    document = fetch_json(endpoint, API_HOSTS)
    return resolve_github_release(package, document, platform, architecture)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package_id")
    parser.add_argument("--platform", required=True, choices=("windows", "linux", "macos"))
    parser.add_argument("--architecture", required=True, choices=("x64", "arm64"))
    args = parser.parse_args()
    try:
        print(json.dumps(asdict(resolve_package(args.package_id, args.platform, args.architecture)), indent=2))
    except ResolutionError as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
