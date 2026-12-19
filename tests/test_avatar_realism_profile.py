import json
import unittest
from pathlib import Path

from tools.learning.avatar_realism.validate_profile import validate_profile


PROFILE_PATH = (
    Path(__file__).parents[1]
    / "tools" / "learning" / "avatar_realism" / "realism_profile.json"
)
IDENTITY_PROFILE_PATH = Path(__file__).parents[1] / "assets" / "avatar_identity_profile.json"


class AvatarRealismProfileTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.profile = json.loads(PROFILE_PATH.read_text(encoding="utf-8"))
        cls.identity_profile = json.loads(IDENTITY_PROFILE_PATH.read_text(encoding="utf-8"))

    def test_repository_profile_is_valid(self):
        self.assertEqual(validate_profile(self.profile, self.identity_profile), [])

    def test_rejects_changing_existing_avatar_identity(self):
        profile = json.loads(json.dumps(self.profile))
        profile["identity_profile_id"] = "new-generated-avatar"
        self.assertTrue(validate_profile(profile, self.identity_profile))

    def test_rejects_unlocking_existing_avatar_identity(self):
        profile = json.loads(json.dumps(self.profile))
        profile["identity_lock"] = False
        self.assertTrue(validate_profile(profile, self.identity_profile))

    def test_rejects_mismatched_repository_identity_profile(self):
        identity = json.loads(json.dumps(self.identity_profile))
        identity["profile_id"] = "different-character"
        self.assertTrue(validate_profile(self.profile, identity))

    def test_rejects_replacing_authoritative_rig(self):
        profile = json.loads(json.dumps(self.profile))
        profile["rig_contract"]["authoritative_rig"] = "new-generated-rig"
        self.assertTrue(validate_profile(profile))

    def test_rejects_automatic_weight_transfer(self):
        profile = json.loads(json.dumps(self.profile))
        profile["rig_contract"]["automatic_cross_rig_weight_transfer"] = True
        self.assertTrue(validate_profile(profile))

    def test_rejects_missing_face_component(self):
        profile = json.loads(json.dumps(self.profile))
        profile["rig_contract"]["preserve_face_components"].remove(
            "FaceCurveDriverComponent"
        )
        self.assertTrue(validate_profile(profile))

    def test_rejects_automatic_promotion(self):
        profile = json.loads(json.dumps(self.profile))
        profile["promotion_policy"]["automatic_promotion"] = True
        self.assertTrue(validate_profile(profile))

    def test_rejects_missing_quality_domain(self):
        profile = json.loads(json.dumps(self.profile))
        profile["evaluation_domains"].remove("skin_material")
        self.assertTrue(validate_profile(profile))

    def test_rejects_missing_provenance_evidence(self):
        profile = json.loads(json.dumps(self.profile))
        profile["required_evidence"].remove("license_provenance")
        self.assertTrue(validate_profile(profile))


if __name__ == "__main__":
    unittest.main()
