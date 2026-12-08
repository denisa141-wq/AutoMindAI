import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from tools.generate_avatar_morph_manifest import (
    JSON_CHUNK, build_manifest, read_glb_json
)


def make_glb(document):
    payload = json.dumps(document, separators=(",", ":")).encode("utf-8")
    payload += b" " * ((4 - len(payload) % 4) % 4)
    total = 12 + 8 + len(payload)
    return struct.pack("<4sII", b"glTF", 2, total) + struct.pack("<II", len(payload), JSON_CHUNK) + payload


class AvatarMorphManifestTests(unittest.TestCase):
    def test_preserves_semantic_names_and_indices(self):
        manifest = build_manifest({
            "meshes": [{
                "name": "Face_Morphs",
                "extras": {"targetNames": ["eyeBlinkLeft", "browDownLeft"]},
                "primitives": [{"targets": [{}, {}]}],
            }]
        })
        self.assertEqual(manifest["meshes"][0]["mesh_name"], "Face_Morphs")
        self.assertEqual(
            manifest["meshes"][0]["targets"],
            [{"index": 0, "name": "eyeBlinkLeft"}, {"index": 1, "name": "browDownLeft"}],
        )

    def test_rejects_more_than_qt_eight_targets(self):
        names = [f"target_{index}" for index in range(9)]
        with self.assertRaisesRegex(ValueError, "limit is 8"):
            build_manifest({"meshes": [{
                "extras": {"targetNames": names},
                "primitives": [{"targets": [{} for _ in names]}],
            }]})

    def test_rejects_duplicate_target_names(self):
        with self.assertRaisesRegex(ValueError, "duplicate"):
            build_manifest({"meshes": [{
                "extras": {"targetNames": ["jawOpen", "jawOpen"]},
                "primitives": [{"targets": [{}, {}]}],
            }]})

    def test_rejects_primitive_name_count_mismatch(self):
        with self.assertRaisesRegex(ValueError, "has 1 targets but 2 target names"):
            build_manifest({"meshes": [{
                "extras": {"targetNames": ["a", "b"]},
                "primitives": [{"targets": [{}]}],
            }]})

    def test_reads_glb_json_chunk(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "fixture.glb"
            path.write_bytes(make_glb({"asset": {"version": "2.0"}, "meshes": []}))
            self.assertEqual(read_glb_json(path)["asset"]["version"], "2.0")

    def test_rejects_invalid_glb_magic(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "invalid.glb"
            path.write_bytes(b"not-a-glb")
            with self.assertRaisesRegex(ValueError, "shorter"):
                read_glb_json(path)


if __name__ == "__main__":
    unittest.main()
