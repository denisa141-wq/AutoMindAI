from pathlib import Path
import ast
import json
import unittest

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "build_female_soft_tissue_calibration_workspace.py"
REGISTRY = ROOT / "assets" / "female_soft_tissue_anatomy_v1.json"


class FemaleSoftTissueCalibrationWorkspaceTests(unittest.TestCase):
    def test_registry_is_126_joint_and_has_unique_source_backed_structures(self):
        data = json.loads(REGISTRY.read_text(encoding="utf-8"))
        self.assertEqual(data["rig"]["joint_count"], 126)
        source_ids = {source["id"] for source in data["sources"]}
        structure_ids = [item["id"] for item in data["structures"]]
        self.assertEqual(len(structure_ids), len(set(structure_ids)))
        self.assertGreaterEqual(len(structure_ids), 25)
        self.assertTrue(all(item["source_id"] in source_ids for item in data["structures"]))

    def test_blender_script_compiles_without_running_blender(self):
        source = SCRIPT.read_text(encoding="utf-8")
        ast.parse(source)
        compile(source, str(SCRIPT), "exec")

    def test_workspace_script_preserves_source_and_blocks_unreviewed_geometry(self):
        source = SCRIPT.read_text(encoding="utf-8")
        required_contracts = (
            "snapshot_source",
            "source_snapshot_before != source_snapshot_after",
            "len(armature.data.bones) != 126",
            '"geometry_created": False',
            '"weights_assigned": False',
            '"runtime_deformation_enabled": False',
            '"UNPLACED"',
            '"NO_GUESSED_POSITION"',
        )
        for contract in required_contracts:
            self.assertIn(contract, source)


if __name__ == "__main__":
    unittest.main()
