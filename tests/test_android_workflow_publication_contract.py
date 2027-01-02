"""Only the current-main verified workflow may upload a distributable APK."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_authoritative_workflow_is_main_only_and_rechecks_before_upload():
    workflow = (ROOT / ".github/workflows/android-apk.yml").read_text(encoding="utf-8")
    d = chr(36)
    assert "branches: [main]" in workflow
    assert "pull_request:" not in workflow
    assert "workflow_dispatch:" in workflow
    assert workflow.count("run: bash tools/verify_android_main_revision.sh") == 2
    assert "AUTOMINDAI_EXPECTED_SOURCE_REVISION: " + d + "{{ github.sha }}" in workflow
    assert "id: verified_build" in workflow
    assert d + "{{ steps.verified_build.outputs.apk_path }}" in workflow
    upload_start = workflow.index("      - name: Upload verified APK and build information to Actions")
    publish_start = workflow.index("  publish:", upload_start)
    upload_step = workflow[upload_start:publish_start]
    publish_job = workflow[publish_start:]
    assert d + "{{ steps.verified_build.outputs.apk_path }}" in upload_step
    assert "AutoMindAI-*.apk" not in upload_step
    assert 'APK_FILES=("$VERIFIED_DIR"/AutoMindAI-*.apk)' in publish_job
    assert '[[ "${#APK_FILES[@]}" -eq 1 ]]' in publish_job
    assert "app-debug.apk" not in workflow
    assert "needs.build.outputs.stable_signing == 'true'" in workflow


def test_general_ci_does_not_upload_a_branch_build_as_a_release_apk():
    workflow = (ROOT / ".github/workflows/ci.yml").read_text(encoding="utf-8")
    start = workflow.index("  android:\n")
    end = workflow.index("  windows-msvc-x86:\n", start)
    android_job = workflow[start:end]
    assert "assembleDebug" in android_job
    assert "not a distributable release" in android_job
    assert "actions/upload-artifact" not in android_job
    assert "*.apk" not in android_job


def test_all_android_release_scripts_route_through_verified_builder():
    bevy = (ROOT / "tools/build_android_with_bevy.sh").read_text(encoding="utf-8")
    main_wrapper = (ROOT / "tools/build_android_current_main.sh").read_text(encoding="utf-8")
    assert "verify_android_main_revision.sh" in bevy
    assert "build_android_verified.sh" in bevy
    assert ":app:assembleDebug" not in bevy
    assert "git fetch" in main_wrapper
    assert "git worktree add --detach" in main_wrapper
    assert "build_android_verified.sh" in main_wrapper


def test_apk_embeds_full_source_revision_and_does_not_register_before_revalidation():
    manifest = (ROOT / "android/app/src/main/AndroidManifest.xml").read_text(encoding="utf-8")
    gradle = (ROOT / "android/app/build.gradle.kts").read_text(encoding="utf-8")
    builder = (ROOT / "tools/build_android_verified.sh").read_text(encoding="utf-8")
    assert 'android:name="com.automindai.SOURCE_REVISION"' in manifest
    assert 'manifestPlaceholders["automindaiSourceRevision"] = gitHead' in gradle
    assert "aapt" in builder and "dump xmltree" in builder
    assert builder.index("AFTER_BUILD_SHA=") < builder.index("BUILD_TICKET_JSON=")
    assert builder.index("PUBLISH_SHA=") < builder.index("BUILD_TICKET_JSON=")
    assert "find " in builder  # stale output cleanup only
    assert 'find "$ROOT"' not in builder


def test_bundled_qwen_workflow_runs_when_pr_is_retargeted_to_main():
    workflow = (ROOT / ".github/workflows/android-model-bundle-pr.yml").read_text(
        encoding="utf-8"
    )
    assert "types: [opened, synchronize, reopened, edited]" in workflow
    assert "github.event.changes.base.ref != null" in workflow
    assert "branches: [main]" in workflow
    assert "639446688" in workflow
    assert "9465e63a22add5354d9bb4b99e90117043c7124007664907259bd16d043bb031" in workflow


def test_qt_workflow_pins_cmake_to_dependency_equipped_python():
    workflow = (ROOT / ".github/workflows/qt-build.yml").read_text(encoding="utf-8")
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    setup_python = workflow.index("uses: actions/setup-python@")
    pin_python = workflow.index("name: Pin Python interpreter for CTest")
    dependency_install = workflow.index("name: Install Device Gateway CTest dependencies")
    qt_install = workflow.index("uses: jurplel/install-qt-action@")
    configure = workflow.index("      - name: Configure")
    assert setup_python < pin_python < dependency_install < qt_install < configure

    pin_block = workflow[pin_python:dependency_install]
    assert "sys.executable" in pin_block
    assert "AUTOMINDAI_CTEST_PYTHON=$python_executable" in pin_block

    configure_block = workflow[configure : workflow.index("      - name: Build core", configure)]
    assert '"-DPython3_EXECUTABLE=$AUTOMINDAI_CTEST_PYTHON"' in configure_block
    assert 'python_executable="$(python -c' not in configure_block
    # The workflow contract is a pytest test and must not be registered as a
    # plain Python CTest script (which would import it without running tests).
    assert "qt_workflow_python_dependencies_contract" not in cmake

