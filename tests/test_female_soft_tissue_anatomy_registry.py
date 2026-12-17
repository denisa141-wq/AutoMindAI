import json
import unittest
from pathlib import Path

REGISTRY = Path(__file__).resolve().parents[1] / "assets" / "female_soft_tissue_anatomy_v1.json"


class FemaleSoftTissueAnatomyRegistryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data = json.loads(REGISTRY.read_text(encoding="utf-8"))

    def test_schema_and_immutable_mhr_rig(self):
        self.assertEqual(self.data["schema_version"], 1)
        self.assertEqual(self.data["rig"]["joint_count"], 126)
        self.assertTrue(self.data["rig"]["immutable"])

    def test_structure_ids_are_unique_and_sources_resolve(self):
        structures = self.data["structures"]
        ids = [item["id"] for item in structures]
        self.assertEqual(len(ids), len(set(ids)))
        source_ids = {item["id"] for item in self.data["sources"]}
        self.assertTrue(structures)
        for item in structures:
            self.assertIn(item["source_id"], source_ids)
            self.assertIn(item["layer"], self.data["layers"])

    def test_unverified_geometry_and_mappings_are_blocked(self):
        for item in self.data["structures"]:
            self.assertEqual(item["geometry"]["status"], "NOT_CREATED")
            self.assertIsNone(item["geometry"]["coordinate_frame"])
            self.assertEqual(item["mhr_mapping"]["status"], "NOT_MAPPED")
            self.assertEqual(item["deformation"]["status"], "DISABLED")
            self.assertIsNone(item["surface_attachment"]["triangle_index"])

    def test_required_anatomical_coverage(self):
        ids = {item["id"] for item in self.data["structures"]}
        required = {
            "mammary_gland_left", "mammary_gland_right",
            "cooper_ligaments_bilateral", "lactiferous_ducts_bilateral",
            "uterus", "uterine_cervix", "vagina",
            "uterine_tube_left", "uterine_tube_right",
            "ovary_left", "ovary_right", "clitoris",
            "levator_ani_puborectalis", "levator_ani_pubococcygeus",
            "levator_ani_iliococcygeus", "coccygeus",
        }
        self.assertTrue(required.issubset(ids))


if __name__ == "__main__":
    unittest.main()
