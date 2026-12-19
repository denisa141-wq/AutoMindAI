import json
import struct
import tempfile
import unittest
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from tools.validate_avatar_glb import (
    GLB_MAGIC,
    JSON_CHUNK,
    load_gltf_document,
    validate_document,
    validate_manifest_schema,
    ValidationError,
)


MORPHS = [
    "eyeBlinkLeft",
    "eyeBlinkRight",
    "browDownLeft",
    "browDownRight",
    "browInnerUpLeft",
    "browInnerUpRight",
    "mouthSmileLeft",
    "mouthSmileRight",
    "mouthFrownLeft",
    "mouthFrownRight",
    "jawOpen",
    "mouthPucker",
]
JOINTS = [
    "Head",
    "Neck",
    "Eye.L",
    "Eye.R",
    "Hair.Front.01",
    "Hair.Front.02",
    "Hair.Side.L.01",
    "Hair.Side.R.01",
]


def fixture_document(morphs=None):
    morphs = MORPHS if morphs is None else morphs
    nodes = [{"name": name} for name in JOINTS]
    return {
        "asset": {"version": "2.0"},
        "nodes": nodes,
        "skins": [{"joints": list(range(len(nodes)))}],
        "meshes": [{
            "extras": {"targetNames": morphs},
            "primitives": [{"targets": [{} for _ in morphs]}],
        }],
        "animations": [{"channels": [{"target": {"path": "weights"}}]}],
    }


def write_glb(path: Path, document):
    payload = json.dumps(document, separators=(",", ":")).encode("utf-8")
    payload += b" " * ((4 - len(payload) % 4) % 4)
    chunk = struct.pack("<II", len(payload), JSON_CHUNK) + payload
    path.write_bytes(struct.pack("<III", GLB_MAGIC, 2, 12 + len(chunk)) + chunk)


class AvatarGlbValidationTests(unittest.TestCase):
    def setUp(self):
        self.manifest = {
            "schema_version": 1,
            "required_morph_targets": list(MORPHS),
            "required_joints": JOINTS,
        }

    def test_current_repository_manifest_schema_is_supported(self):
        manifest_path = Path(__file__).resolve().parents[1] / "assets" / "avatar_rig_manifest.json"
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        self.assertEqual(manifest["schema_version"], 3)
        validate_manifest_schema(manifest)

    def test_current_manifest_requires_the_complete_18_channel_contract(self):
        manifest_path = Path(__file__).resolve().parents[1] / "assets" / "avatar_rig_manifest.json"
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        required = manifest["required_morph_targets"]
        self.assertEqual(len(required), 18)
        self.assertIn("cheekPuffLeft", required)
        self.assertIn("cheekPuffRight", required)
        fixture_manifest = dict(manifest)
        fixture_manifest["required_joints"] = JOINTS
        fixture_manifest["required_nodes"] = []
        self.assertEqual(validate_document(fixture_document(required), fixture_manifest), [])
        for missing in ("cheekPuffLeft", "cheekPuffRight"):
            document = fixture_document(list(required))
            target_names = document["meshes"][0]["extras"]["targetNames"]
            missing_index = target_names.index(missing)
            target_names.pop(missing_index)
            for primitive in document["meshes"][0]["primitives"]:
                primitive["targets"].pop(missing_index)
            errors = validate_document(document, fixture_manifest)
            self.assertIn(f"Missing required morph target: {missing}", errors)
            self.assertFalse(any("morph targets but" in error for error in errors))

    def test_legacy_manifest_schema_remains_supported(self):
        validate_manifest_schema({"schema_version": 1})

    def test_unknown_manifest_schema_is_rejected(self):
        with self.assertRaisesRegex(ValidationError, "supported versions: 1, 2, 3"):
            validate_manifest_schema({"schema_version": 99})

    def test_valid_gltf_contract(self):
        errors = validate_document(fixture_document(), self.manifest)
        self.assertEqual(errors, [])

    def test_segmented_neck_contract_accepts_unweighted_second_segment(self):
        document = fixture_document()
        neck_index = JOINTS.index("Neck")
        document["nodes"][neck_index]["name"] = "Neck_01"
        document["nodes"].append({"name": "Neck_02"})
        manifest = dict(self.manifest)
        manifest["required_joints"] = [
            "Neck_01" if name == "Neck" else name
            for name in self.manifest["required_joints"]
        ]
        manifest["required_nodes"] = ["Neck_02"]
        self.assertEqual(validate_document(document, manifest), [])

    def test_missing_second_neck_segment_is_reported(self):
        document = fixture_document()
        neck_index = JOINTS.index("Neck")
        document["nodes"][neck_index]["name"] = "Neck_01"
        manifest = dict(self.manifest)
        manifest["required_joints"] = [
            "Neck_01" if name == "Neck" else name
            for name in self.manifest["required_joints"]
        ]
        manifest["required_nodes"] = ["Neck_02"]
        errors = validate_document(document, manifest)
        self.assertIn("Missing required node: Neck_02", errors)

    def test_animation_must_include_morph_weights(self):
        document = fixture_document()
        document["animations"] = [{"channels": [{"target": {"path": "translation"}}]}]
        errors = validate_document(document, self.manifest)
        self.assertTrue(any("morph-weight channel" in error for error in errors))

    def test_missing_animation_is_reported(self):
        document = fixture_document()
        document.pop("animations")
        errors = validate_document(document, self.manifest)
        self.assertTrue(any("facial animation clip" in error for error in errors))

    def test_missing_morph_target_is_reported(self):
        document = fixture_document()
        document["meshes"][0]["extras"]["targetNames"].remove("mouthPucker")
        errors = validate_document(document, self.manifest)
        self.assertTrue(any("Missing required morph target: mouthPucker" in e for e in errors))

    def test_joint_must_belong_to_skin(self):
        document = fixture_document()
        document["skins"][0]["joints"].remove(JOINTS.index("Hair.Side.R.01"))
        errors = validate_document(document, self.manifest)
        self.assertTrue(
            any("not referenced by any skin: Hair.Side.R.01" in e for e in errors)
        )

    def test_morph_names_must_match_primitive_target_count(self):
        document = fixture_document()
        document["meshes"][0]["primitives"][0]["targets"].pop()
        errors = validate_document(document, self.manifest)
        self.assertTrue(
            any(
                f"has {len(MORPHS) - 1} morph targets but {len(MORPHS)} target names" in e
                for e in errors
            )
        )

    def test_glb_header_and_json_chunk_are_read(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "avatar.glb"
            write_glb(path, fixture_document())
            loaded = load_gltf_document(path)
            self.assertEqual(loaded["asset"]["version"], "2.0")

    def test_invalid_glb_magic_is_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "bad.glb"
            path.write_bytes(b"not-a-glb-file")
            with self.assertRaises(ValueError):
                load_gltf_document(path)


if __name__ == "__main__":
    unittest.main()
