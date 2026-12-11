import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.validate_avatar_production_readiness import validate_readiness


class AvatarProductionReadinessTests(unittest.TestCase):
    def make_profile(self, root: Path) -> dict:
        for folder in ("assets/metahuman", "assets/custom"):
            (root / folder).mkdir(parents=True, exist_ok=True)
            (root / folder / "source.asset").write_text("licensed test placeholder", encoding="utf-8")
        return {
            "identity_lock": True,
            "visual_target": "photorealistic adult female digital human matching the approved AutoMindAI portrait reference",
            "renderers": {
                "metahuman": {"source_asset": "assets/metahuman/source.asset"},
                "custom": {"source_asset": "assets/custom/source.asset"},
            },
            "status": {
                "metahuman_visual_match_verified": True,
                "custom_visual_match_verified": True,
                "side_by_side_render_verified": True,
            },
        }

    def test_accepts_complete_production_profile(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.assertEqual(validate_readiness(self.make_profile(root), root), [])

    def test_rejects_missing_source_assets_and_visual_approval(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            profile = self.make_profile(root)
            profile["renderers"]["metahuman"]["source_asset"] = None
            profile["status"]["side_by_side_render_verified"] = False
            errors = validate_readiness(profile, root)
            self.assertTrue(any("metahuman: source_asset" in item for item in errors))
            self.assertTrue(any("side_by_side_render_verified" in item for item in errors))

    def test_rejects_paths_outside_repository(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            profile = self.make_profile(root)
            profile["renderers"]["custom"]["source_asset"] = "../outside.asset"
            errors = validate_readiness(profile, root)
            self.assertTrue(any("must stay inside the repository" in item for item in errors))

    def test_rejects_unverified_custom_source_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            profile = self.make_profile(root)
            (root / "assets/custom/source.asset").unlink()
            errors = validate_readiness(profile, root)
            self.assertTrue(any("source_asset does not exist" in item for item in errors))


if __name__ == "__main__":
    unittest.main()
