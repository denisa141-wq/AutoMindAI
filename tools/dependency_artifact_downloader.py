#!/usr/bin/env python3
"""Download one artifact into private staging and publish it only after SHA-256 verification."""
from __future__ import annotations

import hashlib
import os
import re
import stat
import tempfile
import uuid
from pathlib import Path
from typing import Any, Iterable
from urllib.error import HTTPError, URLError
from urllib.request import Request, build_opener

from tools.dependency_release_resolver import (
    AllowlistedRedirectHandler,
    DEFAULT_TIMEOUT_SECONDS,
    ResolutionError,
    _validate_https_url,
)

CHUNK_SIZE = 1024 * 1024


def download_verified_artifact(
    url: str,
    expected_sha256: str,
    allowed_hosts: Iterable[str],
    max_bytes: int,
    staging_dir: str | Path,
    *,
    expected_size: int,
    timeout: int = DEFAULT_TIMEOUT_SECONDS,
    opener: Any | None = None,
) -> Path:
    """Download and hash an artifact; return a path only after atomic publication.

    The function never extracts, executes, or installs the downloaded content.
    """
    if not isinstance(expected_sha256, str) or re.fullmatch(r"[0-9a-fA-F]{64}", expected_sha256) is None:
        raise ResolutionError("Expected SHA-256 must contain exactly 64 hexadecimal characters")
    if isinstance(max_bytes, bool) or not isinstance(max_bytes, int) or max_bytes <= 0:
        raise ResolutionError("Maximum artifact size must be a positive integer")
    if (
        isinstance(expected_size, bool) or not isinstance(expected_size, int)
        or expected_size <= 0 or expected_size > max_bytes
    ):
        raise ResolutionError("Expected artifact size is invalid or exceeds the configured limit")
    allowed = {host.lower() for host in allowed_hosts if isinstance(host, str)}
    if not allowed:
        raise ResolutionError("Artifact host allowlist is empty")
    _validate_https_url(url, allowed)

    staging = Path(staging_dir)
    staging.mkdir(mode=0o700, parents=True, exist_ok=True)
    if staging.is_symlink() or not staging.is_dir():
        raise ResolutionError("Staging path must be a real directory, not a symlink")
    staging = staging.resolve(strict=True)
    # Existing directories are not affected by mkdir(mode=...). Reject a shared
    # staging directory rather than exposing downloaded artifacts to other users.
    if os.name == "posix":
        staging_mode = stat.S_IMODE(staging.stat().st_mode)
        if staging_mode & 0o077:
            raise ResolutionError("Staging directory permissions must be private (0700)")

    request = Request(url, headers={
        "Accept": "application/octet-stream",
        "User-Agent": "AutoMindAI-DependencyInstaller/1.0",
    })
    active_opener = opener or build_opener(AllowlistedRedirectHandler(allowed))
    temporary_path: Path | None = None
    descriptor: int | None = None
    try:
        try:
            response = active_opener.open(request, timeout=timeout)
        except (HTTPError, URLError, TimeoutError, OSError) as exc:
            raise ResolutionError(f"Artifact download failed: {exc}") from exc
        with response:
            final_url = response.geturl()
            _validate_https_url(final_url, allowed)
            status = getattr(response, "status", 200)
            if status != 200:
                raise ResolutionError(f"Artifact server returned unexpected HTTP status: {status}")
            raw_length = response.headers.get("Content-Length")
            declared_length: int | None = None
            if raw_length is not None:
                if not isinstance(raw_length, str) or not raw_length.isdecimal():
                    raise ResolutionError("Artifact Content-Length is malformed")
                declared_length = int(raw_length)
                if declared_length <= 0 or declared_length > max_bytes:
                    raise ResolutionError("Artifact Content-Length is invalid or exceeds the size limit")
                if expected_size is not None and declared_length != expected_size:
                    raise ResolutionError("Artifact Content-Length does not match release metadata")

            descriptor, raw_path = tempfile.mkstemp(prefix=".automindai-", suffix=".part", dir=staging)
            temporary_path = Path(raw_path)
            if hasattr(os, "fchmod"):
                os.fchmod(descriptor, 0o600)
            digest = hashlib.sha256()
            total = 0
            with os.fdopen(descriptor, "wb") as output:
                descriptor = None
                while True:
                    chunk = response.read(CHUNK_SIZE)
                    if not chunk:
                        break
                    if not isinstance(chunk, bytes):
                        raise ResolutionError("Artifact stream returned a non-byte chunk")
                    total += len(chunk)
                    if total > max_bytes or (expected_size is not None and total > expected_size):
                        raise ResolutionError("Artifact stream exceeded its declared size limit")
                    digest.update(chunk)
                    output.write(chunk)
                output.flush()
                os.fsync(output.fileno())

        if total <= 0:
            raise ResolutionError("Artifact download is empty")
        if declared_length is not None and total != declared_length:
            raise ResolutionError("Downloaded byte count does not match Content-Length")
        if expected_size is not None and total != expected_size:
            raise ResolutionError("Downloaded byte count does not match release metadata")
        if digest.hexdigest().lower() != expected_sha256.lower():
            raise ResolutionError("Downloaded artifact SHA-256 does not match trusted release metadata")

        final_path = staging / f"artifact-{digest.hexdigest()}-{uuid.uuid4().hex}.bin"
        os.replace(temporary_path, final_path)
        temporary_path = None
        try:
            directory_fd = os.open(staging, os.O_RDONLY)
            try:
                os.fsync(directory_fd)
            finally:
                os.close(directory_fd)
        except OSError:
            # The file itself was fsynced before atomic publication. Some platforms
            # do not support fsync on directory handles.
            pass
        return final_path
    finally:
        if descriptor is not None:
            os.close(descriptor)
        if temporary_path is not None:
            try:
                temporary_path.unlink(missing_ok=True)
            except OSError:
                pass
