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

    def test_unreal_import_uses_checked_in_source_fbx_directory(self):
        source = (ROOT / "tools/import_mhr_lods_into_unreal.py").read_text(encoding="utf-8")
        self.assertIn('FBX_DIR = MHR_DIR / "SourceFBX"', source)
        self.assertIn('Unreal/AutoMindAICompanion/Content/Characters/MHR/SourceFBX/', source)
        self.assertIn('require_file(FBX_DIR / f"lod{lod_index}.fbx")', source)

    def test_unreal_import_uses_ue56_three_argument_api(self):
        source = (ROOT / "tools/import_mhr_lods_into_unreal.py").read_text(encoding="utf-8")
        self.assertIn(
            "unreal.SkeletalMeshEditorSubsystem.import_lod(\n"
            "        skeletal_mesh, lod_index, source\n"
            "    )",
            source,
        )
        self.assertNotIn(
            "import_lod(skeletal_mesh, lod_index, source, True)", source
        )
        self.assertIn("if imported_index != lod_index:", source)
        self.assertIn("get_lod_count(skeletal_mesh)", source)
        self.assertIn("EXPECTED_LOD_COUNT = 7", source)

    def test_unreal_import_checks_canonical_rig_and_morph_targets(self):
        source = (ROOT / "tools/import_mhr_lods_into_unreal.py").read_text(encoding="utf-8")
        self.assertIn('EXPECTED_MORPH_TARGET_COUNT = 117', source)
        self.assertIn('manifest.get("required_joints", [])', source)
        self.assertIn("options.skeletal_mesh_import_data.import_morph_targets = True", source)
        self.assertIn("actual_bones != expected_bones", source)

    def test_scripts_preserve_native_rig_and_weights(self):
        blender = (ROOT / "tools/import_mhr_native_rig.py").read_text(encoding="utf-8")
        unreal_source = (ROOT / "tools/import_mhr_lods_into_unreal.py").read_text(encoding="utf-8")
        self.assertIn("automatic_bone_orientation=False", blender)
        self.assertIn("does not rebuild", unreal_source.lower())
        self.assertIn('"legacy_skin_weights_transferred": False', unreal_source)


if __name__ == "__main__":
    unittest.main()
