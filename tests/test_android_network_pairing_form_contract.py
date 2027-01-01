from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_gateway_endpoint_and_device_id_fields_have_distinct_hints_and_input_types():
    source = (ROOT / "android/app/src/main/java/com/automindai/network/DeviceNetworkActivity.kt").read_text(
        encoding="utf-8"
    )
    assert '"например, devagent-main"' in source
    assert '"например, desktop-peer"' in source
    assert '"например, relay-eu"' in source
    assert '"например, desktop-office"' in source
    assert '"wss://host:port/device-gateway/ws", uri = true' in source
    assert "inputType = if (uri)" in source


def test_avatar_backend_failures_do_not_mark_the_local_portrait_as_broken():
    source = (ROOT / "android/app/src/main/java/com/automindai/MainActivity.kt").read_text(
        encoding="utf-8"
    )
    assert 'setAvatarSubsystemError("Портрет работает; сервер ИИ недоступен или не настроен.")' in source
    assert 'setAvatarSubsystemError("Портрет работает; ошибка распознавания речи.")' in source
    assert 'setAvatarSubsystemError("Портрет работает; ошибка синтеза речи.")' in source


def test_android_reports_2d_photo_separately_from_real_3d_mhr_model():
    activity = (ROOT / "android/app/src/main/java/com/automindai/MainActivity.kt").read_text(
        encoding="utf-8"
    )
    portrait = (ROOT / "android/app/src/main/java/com/automindai/AvatarPortraitView.kt").read_text(
        encoding="utf-8"
    )
    assert "2D фото" in activity
    assert "3D MHR" in activity
    assert "MhrAvatar3DView(this" in activity
    assert "mhrAvatar3DView?.setRenderingEnabled(use3D)" in activity
    assert "avatar3DReady" in activity
    assert "never treated as a 3D model" in portrait
    assert "true 3D rendering is provided by MhrAvatar3DView" in portrait
    assert "3D GIF" not in activity
    assert "hasThreeDimensionalGif" not in activity


def test_verified_qwen_download_switches_embedded_runtime_model_without_restart():
    source = (ROOT / "android/app/src/main/java/com/automindai/MainActivity.kt").read_text(
        encoding="utf-8"
    )
    assert "QwenModelDownload.isInstalled(applicationContext)" in source
    assert "embeddedModelManager.updateModelFile(selectedModel)" in source
