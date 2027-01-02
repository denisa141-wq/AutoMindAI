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
    assert 'setAvatarSubsystemError("Аватар доступен; модель ИИ не ответила.")' in source
    assert 'setAvatarSubsystemError("Портрет работает; ошибка распознавания речи.")' in source
    # TTS availability is a separate voice diagnostic, not an avatar health
    # failure. Keep the portrait usable when speech output is unavailable.
    configure_start = source.index("private fun configureTts(")
    speak_start = source.index("private fun speak(", configure_start)
    hardware_start = source.index("private fun updateHardwareInfo(", speak_start)
    configure_tts = source[configure_start:speak_start]
    speak = source[speak_start:hardware_start]
    assert "offlineVoiceStatusView?.text = getString(R.string.voice_tts_not_ready)" in configure_tts
    assert "offlineVoiceStatusView?.text = getString(R.string.main_activity_19)" in configure_tts
    assert "offlineVoiceStatusView?.text = \"Офлайн-озвучивание недоступно: $reason\"" in speak
    assert "setAvatarSubsystemError(" not in configure_tts
    assert "setAvatarSubsystemError(" not in speak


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


def test_all_federated_android_channels_have_runtime_consumers():
    source = (ROOT / "android/app/src/main/java/com/automindai/MainActivity.kt").read_text(
        encoding="utf-8"
    )
    for module in ("CHAT", "AVATAR", "VOICE", "SYSTEM", "AGENTS", "MODEL", "TRADING"):
        assert f"federation.subscribe(DeviceFederationModule.{module})" in source
    assert "model.infer.request" in source
    assert "model.infer.response" in source
    assert "Paper Trading" in source + (ROOT / "android/app/src/main/res/values/strings.xml").read_text(encoding="utf-8")


def test_local_gateway_discovery_is_automatic_and_can_be_retried_from_network_screen():
    runtime = (ROOT / "android/app/src/main/java/com/automindai/DeviceFederationRuntime.kt").read_text(
        encoding="utf-8"
    )
    app = (ROOT / "android/app/src/main/java/com/automindai/network/DeviceNetworkActivity.kt").read_text(
        encoding="utf-8"
    )
    assert "deviceFederation.startLocalDiscovery()" in runtime
    assert "Повторить поиск локального DevAgent / Gateway" in app + (ROOT / "android/app/src/main/res/values/strings.xml").read_text(encoding="utf-8")
    assert "federation.startLocalDiscovery()" in app
    assert "Обнаружение не выполняет pairing" in app + (ROOT / "android/app/src/main/res/values/strings.xml").read_text(encoding="utf-8")


def test_federated_model_requests_use_bounded_on_device_inference_and_return_status():
    source = (ROOT / "android/app/src/main/java/com/automindai/MainActivity.kt").read_text(
        encoding="utf-8"
    )
    assert '"model.infer.request" -> handleFederatedModelRequest(event)' in source
    assert 'event.payload.optString("prompt")' in source
    assert 'prompt.length > 12_000' in source
    assert 'requestedTokens !in 1..256' in source
    assert 'embeddedModelManager.generateOrNull(prompt, requestedTokens)' in source
    assert '"model.infer.response"' in source
    assert '"unavailable"' in source
    assert '"busy"' in source
