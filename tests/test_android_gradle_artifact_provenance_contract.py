from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GRADLE = ROOT / "android/app/build.gradle.kts"


def test_verified_debug_apk_forces_package_task_to_run_without_cache():
    source = GRADLE.read_text(encoding="utf-8")
    start = source.index('if (name == "packageDebug")')
    end = source.index('\n    }\n}', start) + len('\n    }')
    block = source[start:end]
    assert 'it.substringAfterLast(\':\') == "verifyAndPublishDebugApkArtifact"' in block
    assert "outputs.upToDateWhen { false }" in block
    assert 'outputs.cacheIf("Verified debug APKs must be packaged in this invocation") { false }' in block


def test_debug_artifact_is_not_published_unless_package_task_did_work():
    source = GRADLE.read_text(encoding="utf-8")
    start = source.index('tasks.register("verifyAndPublishDebugApkArtifact")')
    end = source.index('\ntasks.register("verifyAndPublishReleaseApkArtifact")', start)
    block = source[start:end]
    assert 'if (!taskProducedOrRestoredOutputs(packaging))' in block
    assert 'throw GradleException(' in block
    assert 'Refusing to publish a debug APK' in block
    assert 'finishAutoMindAiBuild(debugPublishBuildId, "failed")' in block
    assert 'registerAutoMindAiArtifact(file("$buildDir/outputs/apk/debug/app-debug.apk")' in block
