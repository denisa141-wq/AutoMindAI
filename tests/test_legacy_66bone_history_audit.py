import json
import struct
import unittest

from tools.audit_legacy_66bone_history import parse_glb_skins


def make_glb(joint_count: int) -> bytes:
    document = {
        "asset": {"version": "2.0"},
        "nodes": [{"name": f"joint_{i}"} for i in range(joint_count)],
        "skins": [{"joints": list(range(joint_count))}],
    }
    payload = json.dumps(document, separators=(",", ":")).encode("utf-8")
    payload += b" " * ((4 - len(payload) % 4) % 4)
    chunk = struct.pack("<I4s", len(payload), b"JSON") + payload
    total = 12 + len(chunk)
    return struct.pack("<4sII", b"glTF", 2, total) + chunk


class GlbSkeletonInventoryTests(unittest.TestCase):
    def test_detects_legacy_66_joint_skin(self):
        report = parse_glb_skins(make_glb(66), "a" * 40, ["legacy.glb"])
        self.assertEqual(report["skins"][0]["joint_count"], 66)
        self.assertEqual(report["skins"][0]["classification"], "LEGACY_66_BONE_CANDIDATE")

    def test_preserves_canonical_mhr_126_classification(self):
        report = parse_glb_skins(make_glb(126), "b" * 40, ["mhr.glb"])
        self.assertEqual(report["skins"][0]["joint_count"], 126)
        self.assertEqual(report["skins"][0]["classification"], "CANONICAL_MHR_126")

    def test_rejects_truncated_or_inconsistent_glb(self):
        with self.assertRaises(ValueError):
            parse_glb_skins(make_glb(66)[:-1], "c" * 40, ["broken.glb"])


if __name__ == "__main__":
    unittest.main()
