import unittest
from tools.mhr_retarget_preflight import build_report


class RetargetPreflightTests(unittest.TestCase):
    def test_blocks_scale_direction_parent_and_deferred_chains(self):
        source = {
            "status": "REVIEW_REQUIRED",
            "scale_diagnostic": {"target_to_mhr_height_ratio": 1.9},
            "deferred_joint_mappings": {"Foot.L": {}, "Thumb.L": {}},
            "joint_comparisons": {
                "Head": {"status": "COMPARED", "bone_direction_angle_degrees": 77,
                         "head_position_delta_normalized": 0.2,
                         "tail_position_delta_normalized": 0.2,
                         "parent_relation": "MISMATCH"}
            }
        }
        report = build_report(source)
        self.assertEqual(report["status"], "BLOCKED")
        self.assertFalse(report["transfer_performed"])
        reasons = {item["reason"] for item in report["blockers"]}
        self.assertIn("global_scale_mismatch", reasons)
        self.assertIn("bone_direction_out_of_tolerance", reasons)
        self.assertIn("parent_chain_mismatch", reasons)
        self.assertIn("deferred_multi_joint_chain", reasons)

    def test_ready_only_when_every_gate_passes(self):
        source = {
            "status": "PASS",
            "scale_diagnostic": {"target_to_mhr_height_ratio": 1.0},
            "deferred_joint_mappings": {},
            "joint_comparisons": {
                "Head": {"status": "COMPARED", "bone_direction_angle_degrees": 2,
                         "head_position_delta_normalized": 0.001,
                         "tail_position_delta_normalized": 0.002,
                         "parent_relation": "MATCH"}
            }
        }
        report = build_report(source)
        self.assertEqual(report["status"], "READY_FOR_STAGED_WEIGHT_TRANSFER")
        self.assertEqual(report["blocker_count"], 0)
        self.assertFalse(report["transfer_performed"])


if __name__ == "__main__":
    unittest.main()


    def test_empty_comparison_cannot_be_marked_ready(self):
        source = {
            "status": "PASS",
            "scale_diagnostic": {"target_to_mhr_height_ratio": 1.0},
            "deferred_joint_mappings": {},
            "joint_comparisons": {},
        }
        report = build_report(source)
        self.assertEqual(report["status"], "BLOCKED")
        self.assertIn("no_joint_comparisons", {b["reason"] for b in report["blockers"]})

    def test_non_finite_or_negative_transform_metrics_are_blocked(self):
        source = {
            "status": "PASS",
            "scale_diagnostic": {"target_to_mhr_height_ratio": float("nan")},
            "deferred_joint_mappings": {},
            "joint_comparisons": {
                "Head": {"status": "COMPARED", "bone_direction_angle_degrees": float("inf"),
                         "head_position_delta_normalized": -0.1,
                         "tail_position_delta_normalized": 0.0,
                         "parent_relation": "MATCH"}
            }
        }
        report = build_report(source)
        self.assertEqual(report["status"], "BLOCKED")
        reasons = {b["reason"] for b in report["blockers"]}
        self.assertIn("global_scale_mismatch", reasons)
        self.assertIn("bone_direction_out_of_tolerance", reasons)
        self.assertIn("head_position_delta_normalized_out_of_tolerance", reasons)
