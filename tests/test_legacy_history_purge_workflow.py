from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
WORKFLOW = ROOT / ".github/workflows/purge-legacy-66bone-history.yml"


def test_history_rewrite_is_manual_and_audit_only_by_default():
    source = WORKFLOW.read_text(encoding="utf-8")
    assert "workflow_dispatch:" in source
    assert "default: audit" in source
    assert "PURGE_66_BONE_HISTORY" in source
    assert "Block rewrite while pull requests are open" in source
    assert "gh pr list" in source
    assert "if: github.ref == 'refs/heads/main'" in source
    assert "pull_request:" not in source
    assert "schedule:" not in source


def test_rewrite_filters_legacy_generator_and_comparison_assets():
    source = WORKFLOW.read_text(encoding="utf-8")
    for path in (
        "tools/create_assistant_glb.py",
        "tools/validate_avatar_geometry.py",
        "tools/build_mhr_anatomy_alignment_plan.py",
        "tools/compare_mhr_rest_transforms.py",
        "tools/stage_mhr_legacy_anatomy.py",
    ):
        assert f"--path {path}" in source


def test_rewrite_preserves_mhr_126_and_verifies_all_refs():
    source = WORKFLOW.read_text(encoding="utf-8")
    assert "assets/mhr_126_bone_catalog_ru.json" in source
    assert "catalog.get(\"expected_bone_count\") != 126" in source
    assert "refs/heads/*:refs/heads/*" in source
    assert "refs/tags/*:refs/tags/*" in source
    assert 'git -C "$MIRROR" rev-list --objects --all' in source
    assert "forbidden-paths.txt" in source


def test_rewrite_preserves_a_recoverable_backup_artifact():
    source = WORKFLOW.read_text(encoding="utf-8")
    assert "AutoMindAI-before-history-rewrite.bundle" in source
    assert "actions/upload-artifact@v7" in source
    assert "retention-days: 90" in source
    assert "automindai-pre-history-rewrite-bundle-${{ github.run_id }}" in source
    assert "rm -f \"$RUNNER_TEMP/AutoMindAI-before-history-rewrite.bundle\"" not in source


def test_history_rewrite_is_manual_only_and_never_push_triggered():
    source = WORKFLOW.read_text(encoding="utf-8")
    assert "on:\n  workflow_dispatch:" in source
    assert "\n  push:" not in source
    assert "MODE: ${{ inputs.mode }}" in source
    assert "if: inputs.mode == 'audit'" in source
    assert "if: inputs.mode == 'rewrite'" in source
