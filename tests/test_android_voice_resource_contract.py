from pathlib import Path
import xml.etree.ElementTree as ET


ROOT = Path(__file__).resolve().parents[1]
ANDROID_NS = "{http://schemas.android.com/apk/res/android}"


def test_voice_status_strings_are_android_resources():
    resources_path = ROOT / "android/app/src/main/res/values/strings.xml"
    resources = ET.parse(resources_path).getroot()
    names = {node.attrib["name"] for node in resources.findall("string")}
    required = {
        "voice_recognition_repeated_error",
        "voice_service_unavailable_retry",
        "avatar_switch_to_2d_first",
        "chat_message_too_long",
        "mood_status_local",
        "speech_gateway_transcript_review",
        "voice_recognition_service_not_installed",
        "voice_recognizer_unavailable",
        "voice_create_recognizer_failed",
        "android_error_fallback",
        "voice_conversation_enabled",
        "voice_start_listening_failed",
    }
    assert required <= names

    activity = (ROOT / "android/app/src/main/java/com/automindai/MainActivity.kt").read_text(
        encoding="utf-8"
    )
    # Android TTS diagnostics are displayed in the foreground Activity, while
    # the optional remote Qwen3-TTS failure belongs to the background service.
    for name in required - {"qwen3_tts_unavailable"}:
        assert f"R.string.{name}" in activity

    background_service = (
        ROOT / "android/app/src/main/java/com/automindai/BackgroundVoiceConversationService.kt"
    ).read_text(encoding="utf-8")
    assert "R.string.qwen3_tts_unavailable" in background_service
    assert "speakWithAndroidTts(text)" in background_service


def test_legacy_and_modern_backup_rules_both_exclude_private_data():
    manifest = ET.parse(ROOT / "android/app/src/main/AndroidManifest.xml").getroot()
    application = manifest.find("application")
    assert application is not None
    assert application.attrib[ANDROID_NS + "allowBackup"] == "false"
    assert application.attrib[ANDROID_NS + "dataExtractionRules"] == "@xml/data_extraction_rules"
    assert application.attrib[ANDROID_NS + "fullBackupContent"] == "@xml/full_backup_content"

    rules = ET.parse(ROOT / "android/app/src/main/res/xml/full_backup_content.xml").getroot()
    domains = {node.attrib["domain"] for node in rules.findall("exclude")}
    assert domains == {"root", "file", "database", "sharedpref", "external"}


def test_qwen3_tts_cancellation_and_queue_backpressure_are_bounded():
    playback = (ROOT / "android/app/src/main/java/com/automindai/speech/Qwen3TtsPlayback.kt").read_text(
        encoding="utf-8"
    )
    gateway = (ROOT / "android/app/src/main/java/com/automindai/speech/SpeechEngineGateway.kt").read_text(
        encoding="utf-8"
    )

    assert "ArrayBlockingQueue(1)" in playback
    assert "worker.queue.clear()" in playback
    assert "cancelActiveGateway()" in playback
    assert "activeGateway = gateway" in playback
    assert "activeCalls" in gateway
    assert "cancelled.set(true)" in gateway
    assert "if (cancelled.get()) call.cancel()" in gateway
