"""Guard the canonical 126-bone MHR skeleton contract."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_manifest_requires_native_126_bone_primary_skeleton():
    manifest = json.loads((ROOT / "assets/avatar_rig_manifest.json").read_text())
    contract = manifest["primary_skeleton_contract"]
    assert contract["expected_bone_count"] == 126
    assert contract["required_in_primary_runtime"] is True
    assert contract["canonical_asset"] == "automindai_mhr_primary_126.glb"
    assert "retired" in contract["legacy_asset_policy"]
    assert "must not be generated" in contract["legacy_asset_policy"]


def test_native_exporter_enforces_exactly_126_bones():
    source = (ROOT / "tools/export_mhr_primary_rig.py").read_text()
    assert "EXPECTED_BONES = 126" in source
    assert "exported_glb_bone_count" in source
    assert "exported_count != EXPECTED_BONES" in source


def test_mhr_workflow_runs_native_export_before_upload():
    workflow = (ROOT / ".github/workflows/mhr-real-fbx-audit.yml").read_text()
    assert "tools/export_mhr_primary_rig.py" in workflow
    assert "automindai_mhr_primary_126.glb" in workflow
    assert "mhr_primary_126_report.json" in workflow


def test_rest_pose_comparison_reports_scale_without_mutating_rigs():
    source = (ROOT / "tools/compare_mhr_rest_transforms.py").read_text()
    assert '"scale_diagnostic"' in source
    assert '"uniform_scale_factor_to_match_mhr_height"' in source
    assert '"automatic_scale_applied": False' in source
