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
    """Authenticate and hash one open file, then extract from that same handle.

    The file is opened without following symlinks where the platform supports
    O_NOFOLLOW. File identity, size and regular-file type are checked using
    descriptor metadata. Hashing and extraction share the same open descriptor,
    eliminating the verify-by-path/reopen-by-path replacement race.
    """
    artifact = Path(artifact_path)
    try:
        verify_artifact_manifest_signature(
            metadata, signature_base64, key_id, trusted_public_keys
        )
    except SignatureVerificationError as exc:
        raise ArtifactPreparationError("Artifact manifest signature is not trusted") from exc

    expected_size = metadata["size"]
    expected_digest = metadata["sha256"]
    if isinstance(expected_size, bool) or not isinstance(expected_size, int) or expected_size < 0:
        raise ArtifactPreparationError("Signed artifact size is invalid")
    if not isinstance(expected_digest, str) or len(expected_digest) != 64:
        raise ArtifactPreparationError("Signed artifact SHA-256 is invalid")

    try:
        before = artifact.lstat()
        if not stat.S_ISREG(before.st_mode):
            raise ArtifactPreparationError("Artifact must be a regular, non-symlink file")
        flags = os.O_RDONLY
        if hasattr(os, "O_BINARY"):
            flags |= os.O_BINARY
        if hasattr(os, "O_NOFOLLOW"):
            flags |= os.O_NOFOLLOW
        descriptor = os.open(artifact, flags)
    except ArtifactPreparationError:
        raise
    except OSError as exc:
        raise ArtifactPreparationError("Unable to safely open artifact") from exc

    with os.fdopen(descriptor, "rb") as stream:
        try:
            opened = os.fstat(stream.fileno())
            if not stat.S_ISREG(opened.st_mode):
                raise ArtifactPreparationError("Opened artifact is not a regular file")
            if (opened.st_dev, opened.st_ino) != (before.st_dev, before.st_ino):
                raise ArtifactPreparationError("Artifact changed while it was being opened")
            if opened.st_size != expected_size:
                raise ArtifactPreparationError("Artifact size does not match signed manifest")

            digest = hashlib.sha256()
            for chunk in iter(lambda: stream.read(1024 * 1024), b""):
                digest.update(chunk)
            if digest.hexdigest() != expected_digest:
                raise ArtifactPreparationError("Artifact SHA-256 does not match signed manifest")

            stream.seek(0)
            try:
                return safe_extract(stream, Path(destination), archive_format)
            except (OSError, ValueError) as exc:
                raise ArtifactPreparationError("Artifact archive failed safe extraction") from exc
        except ArtifactPreparationError:
            raise
