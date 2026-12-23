"""Contract tests for the read-only MHR short-bone audit."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools/audit_mhr_short_bone_weights.py"
WORKFLOW = ROOT / ".github/workflows/mhr-real-fbx-audit.yml"


def test_audit_covers_all_four_flagged_mhr_bones():
    source = SCRIPT.read_text(encoding="utf-8")
    for bone in ("l_foot", "r_foot", "l_wrist_twist", "r_wrist_twist"):
        assert f'"{bone}"' in source


def test_audit_uses_disposable_copies_and_snapshots_source():
    source = SCRIPT.read_text(encoding="utf-8")
    assert "armature.copy()" in source
    assert "mesh.copy()" in source
    assert "source_snapshot(armature, mesh)" in source
    assert "source_skin_weights_edited" in source
    assert "deformation_test_uses_disposable_copies" in source


def test_audit_reports_weight_distribution_and_displacement():
    source = SCRIPT.read_text(encoding="utf-8")
    for field in (
        "influenced_vertices", "coverage_ratio", "mean_weight",
        "p95_weight", "max_displacement_world", "mean_displacement_world",
        "left_right_aggregate_comparison",
    ):
        assert field in source


def test_blender_workflow_runs_the_audit_and_uploads_report():
    workflow = WORKFLOW.read_text(encoding="utf-8")
    assert "tools/audit_mhr_short_bone_weights.py" in workflow
    assert "mhr_short_bone_weight_deformation_audit.json" in workflow
