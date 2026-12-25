from __future__ import annotations

import base64
import hashlib
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest.mock import patch

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

from tools.dependency_artifact_preparation import (
    ArtifactPreparationError,
    verify_and_extract_artifact,
)
from tools.dependency_signature_verifier import canonical_artifact_manifest


class DependencyArtifactPreparationTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.archive = self.root / "package.zip"
        with zipfile.ZipFile(self.archive, "w") as bundle:
            bundle.writestr("bin/tool.txt", "verified")
        self.payload = self.archive.read_bytes()
        self.private_key = Ed25519PrivateKey.from_private_bytes(bytes(range(32)))
        public_key = self.private_key.public_key().public_bytes(
            encoding=serialization.Encoding.Raw,
            format=serialization.PublicFormat.Raw,
        )
        self.keyring = {"publisher-1": base64.b64encode(public_key).decode("ascii")}
        self.metadata = {
            "package_id": "sample",
            "version": "1.0.0",
            "platform": "linux",
            "architecture": "x64",
            "artifact_name": "package.zip",
            "sha256": hashlib.sha256(self.payload).hexdigest(),
            "size": len(self.payload),
        }
        self.signature = base64.b64encode(
            self.private_key.sign(canonical_artifact_manifest(self.metadata))
        ).decode("ascii")

    def tearDown(self):
        self.temp.cleanup()

    def test_verifies_then_extracts(self):
        destination = self.root / "installed"
        count = verify_and_extract_artifact(
            self.archive, self.metadata, self.signature, "publisher-1",
            self.keyring, destination,
        )
        self.assertEqual(count, 1)
        self.assertEqual((destination / "bin" / "tool.txt").read_text(), "verified")

    def test_unknown_publisher_key_fails_before_extraction(self):
        destination = self.root / "not-created"
        with self.assertRaises(ArtifactPreparationError):
            verify_and_extract_artifact(
                self.archive, self.metadata, self.signature, "unknown",
                self.keyring, destination,
            )
        self.assertFalse(destination.exists())

    def test_modified_artifact_fails_before_extraction(self):
        self.archive.write_bytes(self.payload + b"tampered")
        destination = self.root / "not-created"
        with self.assertRaises(ArtifactPreparationError):
            verify_and_extract_artifact(
                self.archive, self.metadata, self.signature, "publisher-1",
                self.keyring, destination,
            )
        self.assertFalse(destination.exists())

    def test_signed_metadata_size_mismatch_fails_before_extraction(self):
        changed = dict(self.metadata, size=self.metadata["size"] + 1)
        signature = base64.b64encode(
            self.private_key.sign(canonical_artifact_manifest(changed))
        ).decode("ascii")
        destination = self.root / "not-created"
        with self.assertRaises(ArtifactPreparationError):
            verify_and_extract_artifact(
                self.archive, changed, signature, "publisher-1",
                self.keyring, destination,
            )
        self.assertFalse(destination.exists())

    def test_path_replacement_after_verification_cannot_change_extracted_bytes(self):
        destination = self.root / "installed-after-race"
        replacement = self.root / "replacement.zip"
        with zipfile.ZipFile(replacement, "w") as bundle:
            bundle.writestr("bin/tool.txt", "attacker-controlled")

        from tools.safe_extract_zip import safe_extract as real_safe_extract

        def replace_path_then_extract(stream, target, archive_format=None):
            self.archive.unlink()
            self.archive.write_bytes(replacement.read_bytes())
            return real_safe_extract(stream, target, archive_format)

        with patch(
            "tools.dependency_artifact_preparation.safe_extract",
            side_effect=replace_path_then_extract,
        ):
            verify_and_extract_artifact(
                self.archive, self.metadata, self.signature, "publisher-1",
                self.keyring, destination,
            )

        self.assertEqual((destination / "bin" / "tool.txt").read_text(), "verified")

    def test_symlink_artifact_is_rejected(self):
        link = self.root / "linked.zip"
        link.symlink_to(self.archive)
        with self.assertRaises(ArtifactPreparationError):
            verify_and_extract_artifact(
                link, self.metadata, self.signature, "publisher-1",
                self.keyring, self.root / "not-created",
            )


if __name__ == "__main__":
    unittest.main()
