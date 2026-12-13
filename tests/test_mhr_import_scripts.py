import ast
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]


class MhrImportScriptContractTests(unittest.TestCase):
    def test_blender_script_is_valid_python(self):
        source = (ROOT / "tools/import_mhr_native_rig.py").read_text(encoding="utf-8")
        ast.parse(source)

    def test_unreal_script_is_valid_python_syntax(self):
        source = (ROOT / "tools/import_mhr_lods_into_unreal.py").read_text(encoding="utf-8")
        ast.parse(source)

    def test_unreal_script_targets_one_shared_skeletal_mesh(self):
        source = (ROOT / "tools/import_mhr_lods_into_unreal.py").read_text(encoding="utf-8")
        self.assertIn('BASE_NAME = "SK_MHR_Body"', source)
        self.assertIn("lod_subsystem.import_lod(skeletal_mesh, lod_index, source, True)", source)
        self.assertIn("for lod_index in range(1, 7)", source)

    def test_scripts_do_not_rebuild_or_retarget_the_rig(self):
        blender = (ROOT / "tools/import_mhr_native_rig.py").read_text(encoding="utf-8")
        unreal_source = (ROOT / "tools/import_mhr_lods_into_unreal.py").read_text(encoding="utf-8")
        self.assertIn("automatic_bone_orientation=False", blender)
        self.assertIn("does not rebuild", unreal_source.lower())


if __await__:
    unittest.main()
