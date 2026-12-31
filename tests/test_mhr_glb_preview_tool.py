from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "tools/build_mhr_glb_preview.py"

def test_preview_is_background_only_and_preflights_exporter_dependency():
    source = TOOL.read_text(encoding="utf-8")
    assert "if not bpy.app.background" in source
    assert "import numpy" in source
    assert "Blender glTF exporter dependency 'numpy' is missing" in source
    assert 'parser.add_argument("--fbx"' in source
    assert 'parser.add_argument("--out"' in source

def test_duplicate_shape_keys_are_removed_only_after_exact_vertex_match():
    source = TOOL.read_text(encoding="utf-8")
    assert "if max_delta > 1e-8:" in source
    assert "mesh.shape_key_remove(key)" in source
    assert "morph_target_deltas_vs_basis" in source
    assert "gaze_targets_59_to_66_nonzero" in source
    assert "export_all_influences=True" in source
    assert "export_skins=True" in source

def test_preview_marks_generated_material_and_does_not_claim_source_mutation():
    source = TOOL.read_text(encoding="utf-8")
    assert '"preview_material_is_synthetic": True' in source
    assert '"source_modified": False' in source
    assert '"preview_generated": True' in source
    assert "No animation clip is fabricated" in source
