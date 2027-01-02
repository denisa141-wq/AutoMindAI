"""The fully verified offline APK must be downloadable from Actions."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_model_bundle_workflow_uploads_apk_only_after_full_verification():
    workflow = (ROOT / ".github/workflows/android-model-bundle-pr.yml").read_text(encoding="utf-8")
    verify = workflow.index("- name: Verify APK identity, signature, alignment and embedded model")
    upload = workflow.index("- name: Upload verified offline APK and build metadata")
    assert upload > verify
    assert "uses: actions/upload-artifact@v7" in workflow[upload:]
    assert "AutoMindAI-Android-offline-" in workflow[upload:]
    assert "android/app/build/outputs/apk/debug/app-debug.apk" in workflow[upload:]
    assert "android/app/build/outputs/apk/debug/AutoMindAI-offline-apk-build-info.txt" in workflow[upload:]
    assert "android/app/build/outputs/apk/debug/AutoMindAI-offline-apk.sha256" in workflow[upload:]
    assert "if-no-files-found: error" in workflow[upload:]
    assert "compression-level: 0" in workflow[upload:]
    assert "retention-days: 14" in workflow[upload:]


def test_offline_apk_metadata_records_identity_and_model_integrity():
    workflow = (ROOT / ".github/workflows/android-model-bundle-pr.yml").read_text(encoding="utf-8")
    assert 'APK_SHA256="$(sha256sum' in workflow
    assert "awk '{print $1}'" in workflow
    for field in (
        "artifact_kind=verified-offline-debug-apk",
        "version_name=$VERSION_NAME",
        "version_code=$VERSION_CODE",
        "source_revision=$REVISION",
        "apk_sha256=$APK_SHA256",
        "embedded_model_sha256=$EMBEDDED_SHA",
        "signature=verified Android debug certificate (not a release signing key)",
    ):
        assert field in workflow
