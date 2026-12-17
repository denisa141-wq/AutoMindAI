#!/usr/bin/env python3
"""Unit tests for exact source provenance matching."""
import importlib.util
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "verify_bonehub_skull_source_match.py"
SPEC = importlib.util.spec_from_file_location("verify_bonehub_skull_source_match", SCRIPT)
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class BoneHubSkullSourceMatchTests(unittest.TestCase):
    def test_exact_hash_and_size_match_is_required(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "candidate.stl"
            path.write_bytes(b"binary-stl-candidate")
            candidate = MODULE.identity(path)
            expected = dict(candidate)
            result = MODULE.compare(expected, candidate)
            self.assertTrue(result["size_matches"])
            self.assertTrue(result["sha256_matches"])

    def test_same_size_but_different_content_is_not_a_match(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "candidate.stl"
            path.write_bytes(b"original")
            expected = MODULE.identity(path)
            path.write_bytes(b"modified")
            candidate = MODULE.identity(path)
            result = MODULE.compare(expected, candidate)
            self.assertFalse(result["size_matches"] is False) if len(b"original") == len(b"modified") else None
            self.assertFalse(result["sha256_matches"])

    def test_source_reference_is_pinned_and_non_mutating(self):
        self.assertEqual(MODULE.SOURCE["revision"], "9cdfccf")
        self.assertEqual(MODULE.SOURCE["license"], "CC-BY-4.0")
        self.assertEqual(set(MODULE.SOURCE["paths"]), {
            "SKULL_CRANIAL_MAXILLA.stl", "SKULL_MANDIBLE.stl"
        })


if __name__ == "__main__":
    unittest.main()
