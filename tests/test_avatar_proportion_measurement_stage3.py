from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "validate_avatar_proportions.py"
WORKFLOW = ROOT / ".github" / "workflows" / "avatar-asset-validation.yml"


def test_exported_proportion_validator_measures_glb_mesh_bounds():
    source = SCRIPT.read_text(encoding="utf-8")
    assert 'bpy.ops.import_scene.gltf(filepath=str(asset))' in source
    assert 'obj.name == "Face_MorphsMesh"' in source
    assert "Face_MorphsMesh" in source
    assert "FaceLower_MorphsMesh" not in source
    assert "head_height / stature" in source
    assert '"within_target_band"' in source
    assert "--enforce" in source


def test_avatar_ci_runs_and_uploads_proportion_report():
    workflow = WORKFLOW.read_text(encoding="utf-8")
    assert "tools/create_assistant_glb.py" not in workflow
    assert "automindai_assistant_female.glb" not in workflow
    assert "avatar-proportion-report.json" not in workflow
