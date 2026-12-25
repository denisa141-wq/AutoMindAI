from __future__ import annotations

import base64
import hashlib
import unittest

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

from tools.dependency_signature_verifier import (
    SignatureVerificationError,
    canonical_artifact_manifest,
    verify_artifact_manifest_signature,
    verify_ed25519_artifact_signature,
)


class DependencySignatureVerifierTests(unittest.TestCase):
    def setUp(self):
        self.private_key = Ed25519PrivateKey.from_private_bytes(bytes(range(32)))
        public_key = self.private_key.public_key().public_bytes(
            encoding=serialization.Encoding.Raw,
            format=serialization.PublicFormat.Raw,
        )
        self.keyring = {"release-2026": base64.b64encode(public_key).decode("ascii")}
        self.metadata = {
            "package_id": "onnxruntime",
            "version": "1.24.0",
            "platform": "windows",
            "architecture": "x64",
            "artifact_name": "onnxruntime-win-x64.zip",
            "sha256": hashlib.sha256(b"artifact").hexdigest(),
            "size": 8,
        }

    def signed_metadata(self):
        payload = canonical_artifact_manifest(self.metadata)
        signature = self.private_key.sign(payload)
        return base64.b64encode(signature).decode("ascii")

    def test_verifies_canonical_manifest_with_pinned_key(self):
        signature = self.signed_metadata()
        result = verify_artifact_manifest_signature(
            self.metadata, signature, "release-2026", self.keyring
        )
        self.assertEqual(result, hashlib.sha256(canonical_artifact_manifest(self.metadata)).hexdigest())

    def test_canonical_manifest_is_independent_of_mapping_order(self):
        first = canonical_artifact_manifest(self.metadata)
        reversed_metadata = dict(reversed(list(self.metadata.items())))
        self.assertEqual(first, canonical_artifact_manifest(reversed_metadata))

    def test_rejects_tampered_manifest(self):
        signature = self.signed_metadata()
        changed = dict(self.metadata, version="1.24.1")
        with self.assertRaises(SignatureVerificationError):
            verify_artifact_manifest_signature(changed, signature, "release-2026", self.keyring)

    def test_rejects_unknown_key_id(self):
        with self.assertRaises(SignatureVerificationError):
            verify_ed25519_artifact_signature(b"payload", base64.b64encode(b"x" * 64).decode(),
                                              "unknown", self.keyring)

    def test_rejects_malformed_key_identifier(self):
        with self.assertRaises(SignatureVerificationError):
            verify_ed25519_artifact_signature(b"payload", "AA==", "../key", self.keyring)

    def test_rejects_malformed_base64(self):
        with self.assertRaises(SignatureVerificationError):
            verify_ed25519_artifact_signature(b"payload", "not-base64!", "release-2026", self.keyring)

    def test_rejects_wrong_key_and_signature_lengths(self):
        with self.assertRaises(SignatureVerificationError):
            verify_ed25519_artifact_signature(b"payload", "AA==", "release-2026", self.keyring)
        with self.assertRaises(SignatureVerificationError):
            verify_ed25519_artifact_signature(
                b"payload", base64.b64encode(b"x" * 64).decode(),
                "short-key", {"short-key": base64.b64encode(b"x" * 31).decode()},
            )

    def test_rejects_missing_trust_roots(self):
        with self.assertRaises(SignatureVerificationError):
            verify_ed25519_artifact_signature(b"payload", "AA==", "release-2026", {})

    def test_rejects_invalid_manifest_fields(self):
        invalid = [
            dict(self.metadata, sha256="A" * 64),
            dict(self.metadata, size=True),
            dict(self.metadata, size=0),
            dict(self.metadata, extra="not-signed"),
            {key: value for key, value in self.metadata.items() if key != "artifact_name"},
            dict(self.metadata, package_id=""),
        ]
        for metadata in invalid:
            with self.subTest(metadata=metadata), self.assertRaises(SignatureVerificationError):
                canonical_artifact_manifest(metadata)

    def test_rejects_empty_payload(self):
        with self.assertRaises(SignatureVerificationError):
            verify_ed25519_artifact_signature(b"", "AA==", "release-2026", self.keyring)


if __name__ == "__main__":
    unittest.main()
