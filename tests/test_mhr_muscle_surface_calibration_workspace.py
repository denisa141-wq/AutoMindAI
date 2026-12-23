from pathlib import Path
import ast
import json
import unittest

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "build_mhr_muscle_surface_calibration_workspace.py"
QUEUE = ROOT / "assets" / "mhr_126_surface_calibration_queue.json"
BONES = ROOT / "assets" / "mhr_126_bone_catalog_ru.json"


class MhrMuscleSurfaceCalibrationWorkspaceTests(unittest.TestCase):
    def test_queue_has_26_unique_unplaced_coarse_bindings(self):
        queue = json.loads(QUEUE.read_text(encoding="utf-8"))
        self.assertEqual(queue["expected_bone_count"], 126)
        self.assertEqual(queue["status"], "SURFACE_CALIBRATION_NOT_STARTED")
        entries = queue["entries"]
        ids = [entry["id"] for entry in entries]
        self.assertEqual(len(entries), 26)
        self.assertEqual(len(ids), len(set(ids)))
        for entry in entries:
            self.assertEqual(entry["status"], "pending_source_level_anatomical_review")
            self.assertIsNone(entry["origin_surface_point"])
            self.assertIsNone(entry["insertion_surface_point"])
            self.assertIsNone(entry["anatomical_origin"])
            self.assertIsNone(entry["anatomical_insertion"])

    def test_all_coarse_segment_references_resolve_to_canonical_mhr_bones(self):
        queue = json.loads(QUEUE.read_text(encoding="utf-8"))
        catalog = json.loads(BONES.read_text(encoding="utf-8"))
        canonical = {bone["name"] for bone in catalog["bones"]}
        self.assertEqual(len(canonical), 126)
        for entry in queue["entries"]:
            self.assertTrue(set(entry["segment_bones"]).issubset(canonical), entry["id"])

    def test_blender_script_compiles_without_running_blender(self):
        source = SCRIPT.read_text(encoding="utf-8")
        ast.parse(source)
        compile(source, str(SCRIPT), "exec")

    def test_workspace_is_non_destructive_and_never_guesses_coordinates(self):
        source = SCRIPT.read_text(encoding="utf-8")
        required = (
            "snapshot_source",
            "snapshot_before != snapshot_after",
            "len(armature.data.bones) != 126",
            "NO_GUESSED_POSITION",
            '"placed_attachment_count": 0',
            '"reviewed_attachment_count": 0',
            '"skin_weights_assigned": False',
            '"runtime_deformation_enabled": False',
            '"unverified_coordinates_written": False',
            "No archived 134-muscle/126-tendon source definitions are inferred",
        )
        for contract in required:
            self.assertIn(contract, source)


if __name__ == "__main__":
    unittest.main()
