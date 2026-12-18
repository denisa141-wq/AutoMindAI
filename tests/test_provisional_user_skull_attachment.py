import pathlib
import unittest

SCRIPT = pathlib.Path(__file__).resolve().parents[1] / "tools" / "attach_user_skull_stl_mhr126.py"


class ProvisionalAttachmentContractTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = SCRIPT.read_text(encoding="utf-8")

    def test_targets_are_native_mhr_joints(self):
        self.assertIn('CRANIUM_BONE = "c_head"', self.source)
        self.assertIn('MANDIBLE_BONE = "c_jaw"', self.source)
        self.assertIn('EXPECTED_JOINTS = 126', self.source)

    def test_bone_parenting_preserves_world_matrix(self):
        self.assertIn('obj.parent_type = "BONE"', self.source)
        self.assertIn('obj.matrix_world = world_before', self.source)
        self.assertIn('obj.parent_bone = bone_name', self.source)

    def test_protects_body_weights_and_hierarchy(self):
        self.assertIn('before_bones == after_bones', self.source)
        self.assertIn('current == before_body[obj.name]', self.source)

    def test_never_welds_or_transfers_weights(self):
        self.assertIn('"meshes_welded": False', self.source)
        self.assertIn('"skin_weights_transferred": False', self.source)

    def test_reports_unreal_runtime_as_skipped(self):
        self.assertIn('"ue56_runtime": "SKIPPED_BY_USER"', self.source)


if __name__ == "__main__":
    unittest.main()
