import json
import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
REPORT = ROOT / "tools" / "anatomy" / "tmj_workbench" / "output" / "AutoMindAI_TMJ_coordinate_frame_audit.json"


class TmjCoordinateFrameAuditTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.report = json.loads(REPORT.read_text(encoding="utf-8"))

    def test_identity_node_transforms_and_exact_jaw_stl_match(self):
        audit = self.report["transform_audit"]
        self.assertTrue(audit["all_identity"])
        self.assertTrue(audit["jaw_geometry_arrays_exactly_match_separate_stl"])

    def test_unknown_units_axes_are_not_promoted_to_anatomical_frame(self):
        decision = self.report["coordinate_frame_decision"]
        self.assertEqual(decision["units"], "UNKNOWN")
        self.assertEqual(decision["axis_convention"], "UNKNOWN")
        self.assertFalse(decision["common_frame_proven"])
        self.assertFalse(decision["pca_axes_are_anatomical"])

    def test_source_geometry_and_avatar_assets_are_protected(self):
        protected = self.report["protected_assets"]
        self.assertFalse(protected["source_mesh_vertices_modified"])
        self.assertFalse(protected["source_mesh_faces_modified"])
        self.assertFalse(protected["mhr_126_modified"])
        self.assertFalse(protected["skin_weights_modified"])


if __name__ == "__main__":
    unittest.main()
