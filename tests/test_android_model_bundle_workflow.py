from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_model_bundle_concurrency_is_scoped_and_skipped_edits_cannot_cancel_builds():
    workflow = (ROOT / ".github/workflows/android-model-bundle-pr.yml").read_text(encoding="utf-8")
    assert "group: android-qwen-bundle-${{ github.event.pull_request.head.repo.full_name || github.repository }}-${{ github.event.pull_request.head.ref || github.ref_name }}-${{ github.event.action == 'edited' && github.event.changes.base.ref == null && github.run_id || 'active' }}" in workflow


def test_feature_branch_pushes_are_verified_once_through_pull_request_event():
    workflow = (ROOT / ".github/workflows/android-model-bundle-pr.yml").read_text(encoding="utf-8")
    assert 'branches: [main, "feat/**"]' in workflow


def test_model_bundle_verification_runs_when_pr_is_retargeted_to_main():
    workflow = (ROOT / ".github/workflows/android-model-bundle-pr.yml").read_text(encoding="utf-8")
    assert "types: [opened, synchronize, reopened, edited]" in workflow
    assert "github.event.changes.base.ref != null" in workflow
