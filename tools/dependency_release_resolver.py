#!/usr/bin/env python3
"""Resolve stable, platform-compatible PyPI wheels without installing or executing them."""
from __future__ import annotations

import argparse
import json
import sys
from dataclasses import asdict, dataclass
from email.message import Message
from pathlib import Path
from typing import Any, Iterable
from urllib.error import HTTPError, URLError
from urllib.parse import urlparse
from urllib.request import HTTPRedirectHandler, Request, build_opener

from packaging.specifiers import InvalidSpecifier, SpecifierSet
from packaging.tags import Tag, sys_tags
from packaging.utils import InvalidWheelFilename, parse_wheel_filename
from packaging.version import InvalidVersion, Version

ROOT = Path(__file__).resolve().parents[1]
CATALOG = ROOT / "assets" / "dependency_catalog.v1.json"
MAX_METADATA_BYTES = 20 * 1024 * 1024
DEFAULT_TIMEOUT_SECONDS = 15


class ResolutionError(RuntimeError):
    """Raised when a release cannot be resolved safely."""


class AllowlistedRedirectHandler(HTTPRedirectHandler):
    def __init__(self, allowed_hosts: set[str]) -> None:
        super().__init__()
        self.allowed_hosts = {host.lower() for host in allowed_hosts}

    def redirect_request(self, request: Request, response: Any, code: int,
                         message: str, headers: Message, new_url: str) -> Request | None:
        try:
            parsed = urlparse(new_url)
            port = parsed.port
        except (TypeError, ValueError) as exc:
            raise ResolutionError("Redirect target URL is malformed") from exc
        if (parsed.scheme != "https" or not parsed.hostname or port not in (None, 443)
                or parsed.username is not None or parsed.password is not None
                or parsed.fragment or parsed.hostname.lower() not in self.allowed_hosts):
            raise ResolutionError(
                "Redirect target must use HTTPS on an allowlisted host and standard port"
            )
        return super().redirect_request(request, response, code, message, headers, new_url)


@dataclass(frozen=True)
class ResolvedWheel:
    package_id: str
    version: str
    filename: str
    url: str
    sha256: str
    source_host: str
    requires_python: str | None
    tags: tuple[str, ...]


def _validate_https_url(url: str, allowed_hosts: Iterable[str]) -> str:
    if not isinstance(allowed_hosts, (list, tuple, set, frozenset)):
        raise ResolutionError("Host allowlist must be an explicit collection")
    try:
        parsed = urlparse(url)
        host = parsed.hostname
    except (TypeError, ValueError) as exc:
        raise ResolutionError("Malformed metadata URL") from exc
    allowed = {item.lower() for item in allowed_hosts if isinstance(item, str)}
    try:
        port = parsed.port
    except ValueError as exc:
        raise ResolutionError("Malformed URL port") from exc
    if (parsed.scheme != "https" or not host or port not in (None, 443)
            or parsed.username is not None or parsed.password is not None
            or parsed.fragment or host.lower() not in allowed):
        raise ResolutionError("URL must use HTTPS and an explicitly allowlisted host")
    return host.lower()


def fetch_json(url: str, allowed_hosts: Iterable[str],
               timeout: int = DEFAULT_TIMEOUT_SECONDS) -> dict[str, Any]:
    allowed = {item.lower() for item in allowed_hosts}
    _validate_https_url(url, allowed)
    request = Request(url, headers={"Accept": "application/json",
                                    "User-Agent": "AutoMindAI-DependencyResolver/1.0"})
    opener = build_opener(AllowlistedRedirectHandler(allowed))
    try:
        with opener.open(request, timeout=timeout) as response:
            final_url = response.geturl()
            _validate_https_url(final_url, allowed)
            payload = response.read(MAX_METADATA_BYTES + 1)
    except (HTTPError, URLError, TimeoutError, OSError) as exc:
        raise ResolutionError(f"Metadata request failed: {exc}") from exc
    if len(payload) > MAX_METADATA_BYTES:
        raise ResolutionError("Metadata response exceeds the configured size limit")
    try:
        data = json.loads(payload.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise ResolutionError("Metadata response is not valid UTF-8 JSON") from exc
    if not isinstance(data, dict):
        raise ResolutionError("Metadata root must be a JSON object")
    return data


def resolve_pypi_document(package: dict[str, Any], document: dict[str, Any],
                          supported_tags: Iterable[Tag] | None = None) -> ResolvedWheel:
    package_id = package.get("id")
    if not isinstance(package_id, str) or not package_id:
        raise ResolutionError("Catalog package id is missing")
    resolver = package.get("resolver")
    if not isinstance(resolver, dict) or resolver.get("type") != "pypi_json":
        raise ResolutionError(f"{package_id}: unsupported resolver type")

    allowed_hosts = package.get("artifact_allowed_hosts", package.get("allowed_hosts", []))
    if not isinstance(allowed_hosts, list) or not allowed_hosts:
        raise ResolutionError(f"{package_id}: artifact host allowlist is empty")

    releases = document.get("releases")
    if not isinstance(releases, dict):
        raise ResolutionError("PyPI metadata does not contain a releases map")

    ordered_tags = list(supported_tags if supported_tags is not None else sys_tags())
    current_tags = set(ordered_tags)
    tag_priority = {tag: index for index, tag in enumerate(ordered_tags)}
    if not current_tags:
        raise ResolutionError("No compatible Python wheel tags are available")

    candidates: list[tuple[Version, int, dict[str, Any], tuple[str, ...]]] = []
    for version_text, files in releases.items():
        try:
            version = Version(version_text)
        except (InvalidVersion, TypeError):
            continue
        if version.is_prerelease or version.is_devrelease or version.local is not None:
            continue
        if not isinstance(files, list):
            continue
        for item in files:
            if not isinstance(item, dict) or item.get("packagetype") != "bdist_wheel":
                continue
            if item.get("yanked") is not False:
                continue
            filename = item.get("filename")
            url = item.get("url")
            digests = item.get("digests")
            if not isinstance(filename, str) or not isinstance(url, str) or not isinstance(digests, dict):
                continue
            try:
                wheel_name, wheel_version, _build, wheel_tags = parse_wheel_filename(filename)
            except InvalidWheelFilename:
                continue
            if wheel_name != resolver.get("distribution", package_id.replace("_", "-")):
                # Compare normalized names through packaging's canonicalize_name.
                from packaging.utils import canonicalize_name
                if canonicalize_name(wheel_name) != canonicalize_name(
                    str(resolver.get("distribution", package_id.replace("_", "-")))
                ):
                    continue
            if wheel_version != version:
                continue
            matching_tags = wheel_tags.intersection(current_tags)
            if not matching_tags:
                continue
            requires_python = item.get("requires_python")
            if requires_python:
                try:
                    if not SpecifierSet(requires_python).contains(
                        Version(".".join(map(str, sys.version_info[:3]))),
                        prereleases=False
                    ):
                        continue
                except InvalidSpecifier:
                    continue
            digest = digests.get("sha256")
            if (not isinstance(digest, str) or len(digest) != 64
                    or any(ch not in "0123456789abcdefABCDEF" for ch in digest)):
                continue
            _validate_https_url(url, allowed_hosts)
            best_tag_priority = min(tag_priority[tag] for tag in matching_tags)
            candidates.append((version, best_tag_priority, item,
                               tuple(sorted(str(tag) for tag in matching_tags))))

    if not candidates:
        raise ResolutionError(
            f"{package_id}: no stable, non-yanked wheel matches this Python/OS/CPU"
        )

    candidates.sort(key=lambda candidate: (candidate[0], -candidate[1]), reverse=True)
    version, _tag_priority, item, matched_tags = candidates[0]
    host = _validate_https_url(item["url"], allowed_hosts)
    return ResolvedWheel(
        package_id=package_id,
        version=str(version),
        filename=item["filename"],
        url=item["url"],
        sha256=item["digests"]["sha256"].lower(),
        source_host=host,
        requires_python=item.get("requires_python"),
        tags=matched_tags,
    )


def load_catalog() -> dict[str, Any]:
    try:
        data = json.loads(CATALOG.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise ResolutionError(f"Cannot read dependency catalog: {exc}") from exc
    if not isinstance(data, dict) or not isinstance(data.get("packages"), list):
        raise ResolutionError("Dependency catalog structure is invalid")
    return data


def resolve_package(package_id: str) -> ResolvedWheel:
    package = next((item for item in load_catalog()["packages"]
                    if isinstance(item, dict) and item.get("id") == package_id), None)
    if package is None:
        raise ResolutionError(f"Unknown package id: {package_id}")
    resolver = package.get("resolver")
    if not isinstance(resolver, dict) or resolver.get("type") != "pypi_json":
        raise ResolutionError(f"{package_id}: no supported resolver is configured")
    metadata_url = resolver.get("metadata_url")
    allowed_hosts = resolver.get("metadata_allowed_hosts", [])
    _validate_https_url(metadata_url, allowed_hosts)
    document = fetch_json(metadata_url, allowed_hosts)
    return resolve_pypi_document(package, document)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package_id", help="Catalog package id")
    args = parser.parse_args()
    try:
        print(json.dumps(asdict(resolve_package(args.package_id)), indent=2))
    except ResolutionError as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
