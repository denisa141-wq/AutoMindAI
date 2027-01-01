from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path: str) -> str:
    return (ROOT / path).read_text(encoding="utf-8")


def test_background_stop_waits_until_audio_record_is_released():
    recorder = read("android/app/src/main/java/com/automindai/AndroidPcmAudioRecorder.kt")
    service = read("android/app/src/main/java/com/automindai/BackgroundVoiceConversationService.kt")
    activity = read("android/app/src/main/java/com/automindai/MainActivity.kt")

    assert "fun cancel(onStopped: () -> Unit = {})" in recorder
    release = recorder.index("recorder?.let { runCatching { it.release() } }")
    callback = recorder.index("afterCaptureCallbacks.drain()", release)
    assert release < callback

    assert "EXTRA_STOP_RECEIVER" in service
    assert "RESULT_MICROPHONE_RELEASED" in service
    assert "gatewayRecorder.cancel {" in service
    assert "receiver?.send(RESULT_MICROPHONE_RELEASED, Bundle())" in service
    assert "ResultReceiver(mainHandler)" in activity
    assert "if (resultCode == BackgroundVoiceConversationService.RESULT_MICROPHONE_RELEASED)" in activity


def test_foreground_to_background_waits_for_capture_release():
    activity = read("android/app/src/main/java/com/automindai/MainActivity.kt")
    start = activity.index("private fun stopVoiceConversation(")
    end = activity.index("override fun onRequestPermissionsResult(", start)
    stop_method = activity[start:end]

    assert "stopVoiceConversation { beginBackgroundVoiceAfterForegroundStop() }" in activity
    assert "if (speechCapture.isRecording())" in stop_method
    assert "speechCapture.cancel {" in stop_method
    assert "foregroundMicHandoffPending = true" in stop_method
    assert "onMicrophoneReleased()" in stop_method


def test_background_service_uses_encrypted_history_and_chat_gateway():
    service = read("android/app/src/main/java/com/automindai/BackgroundVoiceConversationService.kt")
    assert "settings.readConversationHistory()" in service
    assert "settings.saveConversationHistory(" in service
    assert "ConversationHistoryStore" not in service
    assert "chatGatewayBaseUrl = settings.readChatGatewayUrl()" in service
    assert "chatGatewayToken = settings.readChatGatewayToken()" in service
    assert "OpenAiChatEndpointPolicy.validateGatewayBaseUrl(chatGatewayUrl)" in service


def test_manifest_declares_private_microphone_foreground_service():
    manifest = read("android/app/src/main/AndroidManifest.xml")
    assert 'android:name=".BackgroundVoiceConversationService"' in manifest
    assert 'android:foregroundServiceType="microphone"' in manifest
    assert 'android:exported="false"' in manifest
    assert "android.permission.FOREGROUND_SERVICE_MICROPHONE" in manifest
    assert "android.permission.POST_NOTIFICATIONS" in manifest
