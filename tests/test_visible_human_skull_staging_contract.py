#!/usr/bin/env python3
"""Contract tests for the non-destructive Visible Human STL staging importer."""
import ast
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "stage_visible_human_skull.py"
AUDIT = ROOT / "assets" / "skull_reference_stl_audit.v1.json"


def literal_assignment(tree, name):
    for node in ast.walk(tree):
        if isinstance(node, ast.Assign):
            for target in node.targets:
                if isinstance(target, ast.Name) and target.id == name:
                    return ast.literal_eval(node.value)
    raise AssertionError(f"Missing literal assignment: {name}")


class VisibleHumanSkullStagingContract(unittest.TestCase):
    def test_import_settings_are_explicit_and_neutral(self):
        source = SCRIPT.read_text(encoding="utf-8")
        tree = ast.parse(source)
        settings = literal_assignment(tree, "STL_IMPORT_SETTINGS")
        self.assertEqual(settings, {
            "global_scale": 1.0,
            "use_scene_unit": False,
            "forward_axis": "Y",
            "up_axis": "Z",
        })
        self.assertIn('global_scale=STL_IMPORT_SETTINGS["global_scale"]', source)
        self.assertIn('use_scene_unit=STL_IMPORT_SETTINGS["use_scene_unit"]', source)
        self.assertIn('forward_axis=STL_IMPORT_SETTINGS["forward_axis"]', source)
        self.assertIn('up_axis=STL_IMPORT_SETTINGS["up_axis"]', source)
        self.assertIn('axis_forward=STL_IMPORT_SETTINGS["forward_axis"]', source)
        self.assertIn('axis_up=STL_IMPORT_SETTINGS["up_axis"]', source)
        self.assertIn('"IDENTITY_Y_FORWARD_Z_UP; RAW_NUMERIC_AXES_RETAINED"', source)

    def test_mhr_fbx_import_settings_match_immutable_rig_contract(self):
        tree = ast.parse(SCRIPT.read_text(encoding="utf-8"))
        settings = literal_assignment(tree, "MHR_FBX_IMPORT_SETTINGS")
        self.assertEqual(settings, {
            "use_manual_orientation": False,
            "global_scale": 1.0,
            "bake_space_transform": False,
            "use_anim": False,
            "ignore_leaf_bones": False,
            "force_connect_children": False,
            "automatic_bone_orientation": False,
            "primary_bone_axis": "Y",
            "secondary_bone_axis": "X",
            "use_prepost_rot": True,
            "axis_forward": "-Z",
            "axis_up": "Y",
        })
        source = SCRIPT.read_text(encoding="utf-8")
        self.assertIn("bpy.ops.import_scene.fbx(filepath=str(args.fbx.resolve()), **MHR_FBX_IMPORT_SETTINGS)", source)
        self.assertIn('"scene_units_before_fbx": scene_units_before_fbx', source)
        self.assertIn('"scene_units_after_fbx": scene_units_after_fbx', source)

    def test_pinned_file_hashes_and_sizes_match_existing_audit(self):
        tree = ast.parse(SCRIPT.read_text(encoding="utf-8"))
        expected = literal_assignment(tree, "EXPECTED_STL")
        audit = json.loads(AUDIT.read_text(encoding="utf-8"))
        audited = {item["name"]: item for item in audit["source_files"]}
        self.assertEqual(set(expected), set(audited))
        for name, item in expected.items():
            self.assertEqual(item["size_bytes"], audited[name]["size_bytes"])
            self.assertEqual(item["sha256"], audited[name]["sha256"])
            self.assertEqual(item["triangle_count"], audited[name]["triangle_count"])
        self.assertIn('identity["sha256"] != expected["sha256"]', SCRIPT.read_text(encoding="utf-8"))

    def test_source_geometry_and_mhr_remain_unmodified(self):
        source = SCRIPT.read_text(encoding="utf-8")
        for invariant in (
            '"source_mesh_immutable"] = True',
            '"source_frame_status"] = "UNKNOWN — DO NOT ALIGN OR DEFORM"',
            '"mhr_bind_pose_modified": False',
            '"mhr_skin_weights_modified": False',
            '"source_stl_vertices_modified": False',
            '"parenting_or_constraints_added": False',
            '"weight_transfer_performed": False',
            '"runtime_deformation_enabled": False',
            '"alignment": {',
            '"performed": False',
        ):
            self.assertIn(invariant, source)

    def test_stl_units_and_anatomical_frame_are_not_guessed(self):
        source = SCRIPT.read_text(encoding="utf-8")
        self.assertIn('"units": "UNKNOWN"', source)
        self.assertIn('"handedness": "UNKNOWN"', source)
        self.assertIn('"origin": "UNKNOWN"', source)
        self.assertIn('"global_scale_applied": 1.0', source)
        self.assertIn('"scene_unit_conversion": False', source)
        self.assertIn("it does not establish the source anatomical frame or physical units", source)


if __name__ == "__main__":
    unittest.main()
