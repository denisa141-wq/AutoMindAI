from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "tools/audit_mhr_fbx_visual_data.py"
REPORT = ROOT / "docs/audits/MHR_LOD0_IMPORT_DATA_AUDIT_2027-01-01.json"


def test_blender_visual_audit_is_repo_relative_and_not_hardcoded_to_a_sandbox():
    source = TOOL.read_text(encoding="utf-8")
    assert "REPO_ROOT = Path(__file__).resolve().parents[1]" in source
    assert "/tmp/automindai-avatar-audit-20270101" not in source
    assert 'parser.add_argument("--fbx"' in source
    assert 'parser.add_argument("--output"' in source
    assert "if not bpy.app.background" in source


def test_blender_visual_audit_reports_import_limitations():
    source = TOOL.read_text(encoding="utf-8")
    assert "shape_key_pairs" in source
    assert "max_position_delta" in source
    assert "does not prove visual appearance" in source
    assert "source FBX or another importer" in source
