import unittest

from tools.build_mhr_anatomy_alignment_plan import build_plan


def fixture():
    return (
        {
            "schema_version": 1,
            "scale_diagnostic": {
                "target_to_mhr_height_ratio": 1.91,
                "uniform_scale_factor_to_match_mhr_height": 0.523,
            },
            "joint_comparisons": {
                "Head": {"status": "COMPARED", "bone_direction_angle_degrees": 77.2,
                         "head_position_delta_normalized": 0.17, "tail_position_delta_normalized": 0.0,
                         "parent_relation": "MATCH", "length_ratio_target_to_mhr": 0.12},
                "UpperArm.L": {"status": "COMPARED", "bone_direction_angle_degrees": 94.3,
                               "head_position_delta_normalized": 0.25, "tail_position_delta_normalized": 0.43,
                               "parent_relation": "MATCH", "length_ratio_target_to_mhr": 0.8},
                "Foot.L": {"status": "DEFERRED"},
            },
        },
        {
            "schema_version": 1,
            "mhr": {"objects": [{"type": "ARMATURE", "name": "body_world", "bone_count": 126}]},
            "legacy_avatar": {"objects": [{"type": "ARMATURE", "name": "Legacy", "bone_count": 66}]},
        },
    )


class AnatomyAlignmentPlanTests(unittest.TestCase):
    def test_builds_region_plan_without_applying_changes(self):
        comparison, frames = fixture()
        result = build_plan(comparison, frames)
        self.assertEqual(result["status"], "CALIBRATION_PLAN_ONLY")
        self.assertIn("head_neck", result["regions"])
        self.assertIn("left_arm", result["regions"])
        self.assertFalse(result["safety"]["source_meshes_modified"])
        self.assertFalse(result["safety"]["skin_weights_modified"])
        self.assertFalse(result["scale_diagnostic"]["applied"])

    def test_requires_exact_primary_and_legacy_rig_counts(self):
        comparison, frames = fixture()
        frames["mhr"]["objects"][0]["bone_count"] = 66
        with self.assertRaisesRegex(ValueError, "126-bone"):
            build_plan(comparison, frames)

    def test_rejects_non_finite_joint_measurements(self):
        comparison, frames = fixture()
        comparison["joint_comparisons"]["Head"]["bone_direction_angle_degrees"] = float("nan")
        with self.assertRaisesRegex(ValueError, "Invalid numeric"):
            build_plan(comparison, frames)

    def test_rejects_invalid_scale_factor(self):
        comparison, frames = fixture()
        comparison["scale_diagnostic"]["uniform_scale_factor_to_match_mhr_height"] = 0
        with self.assertRaisesRegex(ValueError, "scale values"):
            build_plan(comparison, frames)


if __name__ == "__main__":
    unittest.main()
