import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "attach_user_skull_stl_mhr126.py"
HARNESS = ROOT / "tests" / "blender" / "test_provisional_attachment_runtime.py"


class BlenderRuntimeCoverageContractTests(unittest.TestCase):
    def test_dependency_graph_is_updated_before_world_matrix_verification(self):
        source = SCRIPT.read_text(encoding="utf-8")
        self.assertIn("bpy.context.view_layer.update()", source)
        self.assertLess(source.index("bpy.context.view_layer.update()"),
                        source.index("delta = max("))

    def test_runtime_harness_checks_real_jaw_motion(self):
        source = HARNESS.read_text(encoding="utf-8")
        self.assertIn('rig.pose.bones["c_jaw"]', source)
        self.assertIn('matrix_delta(mandible.matrix_world, mandible_world) > 1e-4', source)
        self.assertIn('matrix_delta(cranium.matrix_world, cranium_world) < 1e-6', source)

    def test_runtime_harness_checks_126_bones_and_body_weights(self):
        source = HARNESS.read_text(encoding="utf-8")
        self.assertIn("assert len(arm_data.bones) == 126", source)
        self.assertIn("original_body_weights == current_body_weights", source)


if __name__ == "__main__":
    unittest.main()
