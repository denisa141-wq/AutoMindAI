import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from tools.extract_glb_morph_metadata import extract_morph_metadata
from tools.validate_avatar_glb import ValidationError


TARGETS = ["jawOpen", "tongueOut", "mouthSmileLeft"]
MANIFEST = {"schema_version": 2, "required_morph_targets": TARGETS}


def document():
    return {
        "asset": {"version": "2.0"},
        "nodes": [{"name": "HeadNode", "mesh": 0}, {"name": "TongueNode", "mesh": 1}],
        "meshes": [
            {"name": "Face", "extras": {"targetNames": ["mouthSmileLeft", "jawOpen"]},
             "primitives": [{"targets": [{}, {}]}]},
            {"name": "Tongue", "extras": {"targetNames": ["tongueOut"]},
             "primitives": [{"targets": [{}]}]},
        ],
    }


class GlbMorphMetadataTests(unittest.TestCase):
    def test_extracts_per_mesh_order_and_node_ownership(self):
        result = extract_morph_metadata(document(), MANIFEST)
        self.assertEqual(result["available_targets"], sorted(TARGETS))
        self.assertEqual(result["meshes"][0]["node_names"], ["HeadNode"])
        self.assertEqual(
            result["meshes"][0]["targets"],
            [{"name": "mouthSmileLeft", "index": 0}, {"name": "jawOpen", "index": 1}],
        )
        self.assertEqual(result["meshes"][1]["node_names"], ["TongueNode"])

    def test_rejects_duplicate_names_within_mesh(self):
        data = document()
        data["meshes"][0]["extras"]["targetNames"] = ["jawOpen", "jawOpen"]
        with self.assertRaisesRegex(ValidationError, "duplicate morph"):
            extract_morph_metadata(data, MANIFEST)

    def test_rejects_target_count_mismatch(self):
        data = document()
        data["meshes"][0]["primitives"][0]["targets"].pop()
        with self.assertRaisesRegex(ValidationError, "names/count mismatch"):
            extract_morph_metadata(data, MANIFEST)

    def test_rejects_missing_names_for_mesh_with_targets(self):
        data = document()
        data["meshes"][0]["extras"] = {}
        with self.assertRaisesRegex(ValidationError, "no extras.targetNames"):
            extract_morph_metadata(data, MANIFEST)

    def test_rejects_invalid_node_mesh_reference(self):
        data = document()
        data["nodes"][0]["mesh"] = 99
        with self.assertRaisesRegex(ValidationError, "invalid mesh index"):
            extract_morph_metadata(data, MANIFEST)

    def test_rejects_missing_required_target(self):
        data = document()
        data["meshes"][1]["extras"]["targetNames"] = ["tongueTip"]
        with self.assertRaisesRegex(ValidationError, "missing required morph"):
            extract_morph_metadata(data, MANIFEST)


if __name__ == "__main__":
    unittest.main()
