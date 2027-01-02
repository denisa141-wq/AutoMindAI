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


def test_verified_full_offline_apk_is_uploaded_with_build_metadata():
    workflow = (ROOT / ".github/workflows/android-model-bundle-pr.yml").read_text(encoding="utf-8")
    verify = workflow.index("name: Verify APK identity, signature, alignment and embedded model")
    upload = workflow.index("name: Upload verified full offline APK and build metadata")
    assert verify < upload
    upload_block = workflow[upload:]
    assert "uses: actions/upload-artifact@v7" in upload_block
    assert "AutoMindAI-Android-offline-${{ github.sha }}" in upload_block
    assert "android/app/build/outputs/apk/debug/app-debug.apk" in upload_block
    assert "android/app/build/outputs/apk/debug/AutoMindAI-offline-apk-build-info.txt" in upload_block
    assert "android/app/build/outputs/apk/debug/AutoMindAI-offline-apk.sha256" in upload_block
    assert "if-no-files-found: error" in upload_block
    assert "retention-days: 14" in upload_block
    assert "compression-level: 0" in upload_block
    assert 'APK_SHA="$(sha256sum "$APK" | awk' in workflow
    assert 'ARTIFACT_DIR="$(dirname "$APK")"' in workflow
    for field in (
        "artifact_kind=verified-offline-debug-apk",
        "source_revision=$REVISION",
        "apk_sha256=$APK_SHA",
        "embedded_model_sha256=$EMBEDDED_SHA",
        "signature=apksigner verify passed; Android debug certificate; not release-signed",
    ):
        assert field in workflow




