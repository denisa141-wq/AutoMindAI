import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class AvatarTongueAssetContractTests(unittest.TestCase):
    def test_generator_exports_dedicated_skinned_tongue_with_four_morphs(self):
        source = (ROOT / "tools/create_assistant_glb.py").read_text(encoding="utf-8")
        self.assertIn('tongue = uv_sphere("Tongue_Morphs"', source)
        self.assertIn('skin_to(tongue, "Head")', source)
        for channel in ("tongueOut", "tongueUp", "tongueDown", "tongueCurl"):
            self.assertIn('"' + channel + '"', source)
        self.assertIn("export_morph=True", source)
        self.assertIn("export_skins=True", source)

    def test_rig_manifest_declares_the_same_tongue_channels(self):
        manifest = json.loads((ROOT / "assets/avatar_rig_manifest.json").read_text(encoding="utf-8"))
        required = set(manifest["required_morph_targets"])
        self.assertTrue({"tongueOut", "tongueUp", "tongueDown", "tongueCurl"} <= required)
        self.assertEqual(manifest["tongue_deformation_mode"], "morph_targets")


if __name__ == "__main__":
    unittest.main()
