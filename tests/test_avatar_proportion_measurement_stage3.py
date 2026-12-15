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


def test_avatar_ci_does_not_generate_or_package_legacy_avatar():
    workflow = WORKFLOW.read_text(encoding="utf-8")
    # Keep path filters so edits to the archived generator still trigger review,
    # but prohibit executing it in the active workflow job.
    job_steps = workflow.split("jobs:", 1)[1]
    assert "tools/create_assistant_glb.py" not in job_steps
    assert "automindai_assistant_female.glb" not in job_steps
    assert "avatar-proportion-report.json" not in job_steps
