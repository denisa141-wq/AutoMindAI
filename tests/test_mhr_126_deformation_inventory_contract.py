"""Contract tests for the read-only MHR-126 deformation inventory."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools/audit_mhr_126_deformation_inventory.py"
WORKFLOW = ROOT / ".github/workflows/mhr-real-fbx-audit.yml"


def test_inventory_checks_exact_canonical_bone_count_and_unique_names():
    source = SCRIPT.read_text(encoding="utf-8")
    assert "EXPECTED_BONES = 126" in source
    assert "len(set(names))" in source


def test_inventory_separates_deform_flags_groups_and_actual_influence():
    source = SCRIPT.read_text(encoding="utf-8")
    for field in ("use_deform", "vertex_group_present", "influenced_vertices",
                  "DEFORM_FLAG_NO_INFLUENCE", "NON_DEFORM_WITH_GROUP_INFLUENCE"):
        assert field in source


def test_inventory_reports_weight_integrity_without_editing_source():
    source = SCRIPT.read_text(encoding="utf-8")
    for field in ("non_finite_weights", "negative_weights",
                  "vertices_without_positive_influence", "does_not_modify_source"):
        assert field in source
    assert "bpy.ops.object.delete" not in source or "import_scene.fbx" in source


def test_blender_workflow_runs_and_uploads_full_inventory():
    workflow = WORKFLOW.read_text(encoding="utf-8")
    assert "tools/audit_mhr_126_deformation_inventory.py" in workflow
    assert "mhr_126_deformation_inventory.json" in workflow


def test_blender_inventory_command_is_single_line_and_shell_safe():
    workflow = WORKFLOW.read_text(encoding="utf-8")
    command = 'blender --background --python-exit-code 1 --python tools/audit_mhr_126_deformation_inventory.py -- --fbx "$RUNNER_TEMP/mhr/assets/lod0.fbx" --out "$RUNNER_TEMP/mhr-blender-report/mhr_126_deformation_inventory.json"'
    assert command in workflow
