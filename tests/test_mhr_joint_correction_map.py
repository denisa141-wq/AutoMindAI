import unittest
from tools.build_mhr_joint_correction_map import build_map, quat_from_to

def sample():
    return {"schema_version": 1, "status": "REVIEW_REQUIRED", "mapped_joint_count": 1,
      "joint_comparisons": {"UpperArm.L": {
        "status": "COMPARED", "target_bone": "UpperArm.L", "mhr_bone": "l_uparm", "parent_relation": "MATCH",
        "target": {"head_normalized": [0,0,0], "tail_normalized": [1,0,0], "direction": [1,0,0]},
        "mhr": {"head_normalized": [0,1,0], "tail_normalized": [0,2,0], "direction": [0,1,0]},
        "bone_direction_angle_degrees": 90, "head_position_delta_normalized": 1,
        "tail_position_delta_normalized": 2, "length_ratio_target_to_mhr": 1}}}

class JointCorrectionMapTests(unittest.TestCase):
    def test_map_contains_translation_rotation_and_safety(self):
        out = build_map(sample()); row = out["corrections"]["UpperArm.L"]
        self.assertEqual(row["translation_head_normalized"], [0,1,0])
        self.assertEqual(row["direction_delta_degrees"], 90)
        self.assertFalse(out["safety"]["applied"])
        self.assertFalse(out["safety"]["skin_weights_modified"])
    def test_opposite_direction_quaternion_is_finite(self):
        q = quat_from_to([1,0,0], [-1,0,0])
        self.assertTrue(all(abs(x) <= 1.000001 for x in q))
    def test_rejects_non_finite_landmark(self):
        data = sample()
        data["joint_comparisons"]["UpperArm.L"]["target"]["head_normalized"] = [float("nan"),0,0]
        with self.assertRaisesRegex(ValueError, "invalid head_normalized"): build_map(data)
    def test_rejects_count_mismatch(self):
        data = sample(); data["mapped_joint_count"] = 2
        with self.assertRaisesRegex(ValueError, "mapped_joint_count"): build_map(data)

if __name__ == "__main__": unittest.main()
