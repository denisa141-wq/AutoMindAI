import json
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
REGISTRY = ROOT / "assets" / "muscle_attachment_registry_v1.json"


class MuscleAttachmentRegistryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data = json.loads(REGISTRY.read_text(encoding="utf-8"))

    def test_registry_preserves_mhr_126_as_immutable_rig(self):
        rig = self.data["rig"]
        self.assertEqual(rig["joint_count"], 126)
        self.assertTrue(rig["immutable"])

    def test_seed_catalog_has_21_reference_muscles(self):
        self.assertEqual(len(self.data["muscles"]), 21)
        self.assertEqual(self.data["coverage_summary"]["source_muscle_records"], 21)

    def test_each_muscle_has_origin_and_insertion_measurement_slots(self):
        for muscle in self.data["muscles"]:
            self.assertTrue(muscle["origin_sites"], muscle["id"])
            self.assertTrue(muscle["insertion_sites"], muscle["id"])
            for site in muscle["origin_sites"] + muscle["insertion_sites"]:
                footprint = site["footprint_measurement"]
                self.assertEqual(footprint["status"], "UNMEASURED")
                self.assertIsNone(footprint["length_mm"])
                self.assertIsNone(footprint["width_mm"])
                self.assertIsNone(footprint["area_mm2"])

    def test_no_attachment_is_mapped_to_an_unverified_joint(self):
        for muscle in self.data["muscles"]:
            for site in muscle["origin_sites"] + muscle["insertion_sites"]:
                self.assertEqual(site["rig_mapping"]["status"], "NOT_MAPPED")
                self.assertIsNone(site["rig_mapping"]["mhr_joint_name"])
                self.assertIsNone(site["rig_mapping"]["mhr_joint_index"])

    def test_existing_coarse_bindings_are_not_promoted(self):
        self.assertEqual(self.data["coverage_summary"]["existing_coarse_mhr_binding_entries"], 26)
        self.assertEqual(self.data["coverage_summary"]["calibrated_attachment_sites"], 0)
        self.assertEqual(self.data["coverage_summary"]["measured_footprints"], 0)


if __name__ == "__main__":
    unittest.main()
