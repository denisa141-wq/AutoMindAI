import unittest
from tools.build_mhr_anatomical_landmark_calibration import build_dataset

def side_data(y):
    return {"head_normalized": [0, y, 0], "tail_normalized": [0, y, 1], "direction": [0, 0, 1]}

def sample():
    def side(y):
        return {"head_normalized": [0, y, 0], "tail_normalized": [0, y, 1], "direction": [0, 0, 1]}
    return {"schema_version": 1, "status": "BLOCKED", "scale_diagnostic": {"target_to_mhr_height_ratio": 1.9,
            "uniform_scale_factor_to_match_mhr_height": 0.526}, "joint_comparisons": {
        "Head": {"status": "COMPARED", "target": side(0), "mhr": side(0.2),
                 "bone_direction_angle_degrees": 20, "head_position_delta_normalized": 0.2,
                 "tail_position_delta_normalized": 0},
        "Skip": {"status": "DEFERRED"}}}

class LandmarkCalibrationTests(unittest.TestCase):
    def test_extracts_pairs_without_applying_transforms(self):
        out = build_dataset(sample())
        self.assertEqual(out["landmark_count"], 1)
        self.assertEqual(out["landmarks"][0]["target"]["head"], [0.0, 0.0, 0.0])
        self.assertEqual(out["landmarks"][0]["mhr"]["head"], [0.0, 0.2, 0.0])
        self.assertFalse(out["safety"]["automatic_transform_applied"])
        self.assertFalse(out["safety"]["skin_weights_modified"])
    def test_flags_out_of_tolerance_joint(self):
        self.assertTrue(build_dataset(sample())["landmarks"][0]["calibration_required"])
    def test_rejects_nonfinite_vector(self):
        data = sample(); data["joint_comparisons"]["Head"]["mhr"]["head_normalized"] = [float("nan"), 0, 0]
        with self.assertRaisesRegex(ValueError, "finite 3D vector"):
            build_dataset(data)
    def test_rejects_missing_comparison_rows(self):
        with self.assertRaisesRegex(ValueError, "joint_comparisons missing"):
            build_dataset({"schema_version": 1, "joint_comparisons": {}})
    def test_finger_joints_are_classified_by_side(self):
        data = sample()
        base = data["joint_comparisons"]["Head"]
        for finger in ("Index", "Middle", "Ring"):
            for segment in (1, 2, 3):
                for side in ("L", "R"):
                    data["joint_comparisons"][f"Finger.{finger}.{side}.{segment:02d}"] = {
                        **base, "target": side_data(0), "mhr": side_data(0.01)
                    }
        out = build_dataset(data)
        classified = {x["joint"]: x["region"] for x in out["landmarks"]}
        self.assertEqual(classified["Finger.Index.L.01"], "left_hand_digits")
        self.assertEqual(classified["Finger.Ring.R.03"], "right_hand_digits")
        self.assertNotIn("unclassified", out["regions"])
    def test_scale_is_diagnostic_only(self):
        out = build_dataset(sample())
        self.assertEqual(out["scale_diagnostic"]["candidate_uniform_factor"], 0.526)
        self.assertFalse(out["scale_diagnostic"]["applied"])

if __name__ == "__main__": unittest.main()
