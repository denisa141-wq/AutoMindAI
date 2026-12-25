#!/usr/bin/env python3
"""Verify a downloaded artifact's identity and signature before safe extraction."""
from __future__ import annotations

import hashlib
import os
import stat
from pathlib import Path
from typing import Any, Mapping

from tools.dependency_signature_verifier import (
    SignatureVerificationError,
    verify_artifact_manifest_signature,
)
from tools.safe_extract_zip import safe_extract


class ArtifactPreparationError(ValueError):
    """Raised when an artifact cannot pass the complete trust gate."""


def verify_and_extract_artifact(
    artifact_path: str | Path,
    metadata: Mapping[str, Any],
    signature_base64: str,
    key_id: str,
    trusted_public_keys: Mapping[str, str],
    destination: str | Path,
    *,
    archive_format: str | None = None,
) -> int:
    """Verify exact artifact bytes and signed metadata, then safely extract.

    No extraction is attempted until the signed manifest is trusted and the
    downloaded file's size and SHA-256 match that manifest. Missing publisher
    keys fail closed. The destination must be new; safe_extract publishes it
    atomically and removes its staging tree on failure.
    """
    artifact = Path(artifact_path)
    if artifact.is_symlink() or not artifact.is_file():
        raise ArtifactPreparationError("Artifact must be a regular, non-symlink file")

    try:
        # Validate and authenticate the exact identity fields before trusting
        # any metadata used to compare the downloaded bytes.
        verify_artifact_manifest_signature(
            metadata, signature_base64, key_id, trusted_public_keys
        )
    except SignatureVerificationError as exc:
        raise ArtifactPreparationError("Artifact manifest signature is not trusted") from exc

    expected_size = metadata["size"]
    expected_digest = metadata["sha256"]
    file_stat = artifact.stat()
    if not stat.S_ISREG(file_stat.st_mode) or file_stat.st_size != expected_size:
        raise ArtifactPreparationError("Artifact size does not match signed manifest")

    digest = hashlib.sha256()
    with artifact.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    if digest.hexdigest() != expected_digest:
        raise ArtifactPreparationError("Artifact SHA-256 does not match signed manifest")

    try:
        return safe_extract(artifact, Path(destination), archive_format)
    except (OSError, ValueError) as exc:
        raise ArtifactPreparationError("Artifact archive failed safe extraction") from exc
