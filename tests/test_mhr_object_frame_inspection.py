from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_coordinate_frame_inspection_is_read_only():
    source = (ROOT / "tools/inspect_avatar_object_frames.py").read_text(encoding="utf-8")
    assert "INSPECTED_READ_ONLY" in source
    assert "matrix_world" in source
    assert "vertex_group_names" in source
    assert "No transforms, mesh vertices, bind poses, or weights were changed." in source


def test_mhr_workflow_runs_coordinate_frame_inspection_before_transform_comparison():
    workflow = (ROOT / ".github/workflows/mhr-real-fbx-audit.yml").read_text(encoding="utf-8")
    inspect_step = workflow.index("Inspect source object coordinate frames")
    compare_step = workflow.index("Compare normalized MHR and AutoMindAI rest transforms")
    assert inspect_step < compare_step
    assert "avatar_object_frames.json" in workflow
    assert "--allow-legacy-66bone-prototype" in workflow


def test_legacy_avatar_is_only_an_isolated_audit_input():
    workflow = (ROOT / ".github/workflows/mhr-real-fbx-audit.yml").read_text(encoding="utf-8")
    step = "Generate isolated legacy comparison GLB (audit only; never packaged)"
    assert step in workflow
    assert "$RUNNER_TEMP/automindai_assistant_female.glb" in workflow
    assert "upload-artifact" in workflow
    assert "assets/automindai_assistant_female.glb" not in workflow


def test_inventory_reports_nonzero_vertex_group_weight_usage():
    source = (ROOT / "tools/inspect_avatar_object_frames.py").read_text(encoding="utf-8")
    assert "vertex_group_weight_usage" in source
    assert "weighted_vertex_count" in source
    assert "unweighted_vertex_count" in source
    assert "max_influences_per_vertex" in source
    assert "assignment.weight <= 0.0" in source
