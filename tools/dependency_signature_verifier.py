#!/usr/bin/env python3
"""Fail-closed Ed25519 verification for canonical dependency artifact manifests."""
from __future__ import annotations

import base64
import binascii
import hashlib
import json
import re
from collections.abc import Mapping
from typing import Any

from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey

_KEY_ID = re.compile(r"[A-Za-z0-9._-]{1,64}\\Z")
_SHA256 = re.compile(r"[0-9a-f]{64}\\Z")
_REQUIRED_FIELDS = ("package_id", "version", "platform", "architecture", "artifact_name", "sha256", "size")


class SignatureVerificationError(ValueError):
    """Raised when an artifact signature cannot be trusted."""


def canonical_artifact_manifest(metadata: Mapping[str, Any]) -> bytes:
    """Serialize the exact artifact identity covered by a detached signature."""
    if not isinstance(metadata, Mapping):
        raise SignatureVerificationError("Artifact metadata must be a mapping")
    if set(metadata.keys()) != set(_REQUIRED_FIELDS):
        raise SignatureVerificationError("Artifact metadata fields do not match the signed manifest schema")
    for field in _REQUIRED_FIELDS[:-2]:
        value = metadata[field]
        if not isinstance(value, str) or not value or len(value) > 512:
            raise SignatureVerificationError(f"Invalid artifact manifest field: {field}")
    digest = metadata["sha256"]
    if not isinstance(digest, str) or _SHA256.fullmatch(digest) is None:
        raise SignatureVerificationError("Artifact manifest SHA-256 must be lowercase hexadecimal")
    size = metadata["size"]
    if isinstance(size, bool) or not isinstance(size, int) or size <= 0:
        raise SignatureVerificationError("Artifact manifest size must be a positive integer")
    try:
        return json.dumps(
            {field: metadata[field] for field in _REQUIRED_FIELDS},
            ensure_ascii=False, sort_keys=True, separators=(",", ":"), allow_nan=False,
        ).encode("utf-8")
    except (TypeError, ValueError, UnicodeError) as exc:
        raise SignatureVerificationError("Artifact manifest cannot be canonicalized") from exc


def verify_ed25519_artifact_signature(
    payload: bytes,
    signature_base64: str,
    key_id: str,
    trusted_public_keys: Mapping[str, str],
) -> str:
    """Verify a detached signature using only an explicitly pinned Ed25519 key.

    Returns the SHA-256 of the signed payload. No key discovery, network access,
    algorithm fallback, unsigned mode, or trust-on-first-use is provided.
    """
    if not isinstance(payload, bytes) or not payload:
        raise SignatureVerificationError("Signed payload must be non-empty bytes")
    if not isinstance(key_id, str) or _KEY_ID.fullmatch(key_id) is None:
        raise SignatureVerificationError("Invalid signing key identifier")
    if not isinstance(trusted_public_keys, Mapping) or key_id not in trusted_public_keys:
        raise SignatureVerificationError("Signing key is not present in the trusted keyring")
    encoded_key = trusted_public_keys[key_id]
    if not isinstance(encoded_key, str):
        raise SignatureVerificationError("Trusted public key must be base64 text")
    try:
        public_key_bytes = base64.b64decode(encoded_key, validate=True)
        signature = base64.b64decode(signature_base64, validate=True)
    except (binascii.Error, ValueError, TypeError) as exc:
        raise SignatureVerificationError("Malformed base64 signing material") from exc
    if len(public_key_bytes) != 32:
        raise SignatureVerificationError("Ed25519 public key must be exactly 32 bytes")
    if len(signature) != 64:
        raise SignatureVerificationError("Ed25519 signature must be exactly 64 bytes")
    try:
        Ed25519PublicKey.from_public_bytes(public_key_bytes).verify(signature, payload)
    except (InvalidSignature, ValueError) as exc:
        raise SignatureVerificationError("Artifact signature verification failed") from exc
    return hashlib.sha256(payload).hexdigest()


def verify_artifact_manifest_signature(
    metadata: Mapping[str, Any],
    signature_base64: str,
    key_id: str,
    trusted_public_keys: Mapping[str, str],
) -> str:
    """Canonicalize and verify an artifact manifest with a pinned trust root."""
    payload = canonical_artifact_manifest(metadata)
    return verify_ed25519_artifact_signature(payload, signature_base64, key_id, trusted_public_keys)
