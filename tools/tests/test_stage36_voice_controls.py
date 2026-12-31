"""Static regression checks for the Stage36 voice output controls."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
HEADER = ROOT / "src/gui/voice_playback_controller.hpp"
SOURCE = ROOT / "src/gui/voice_playback_controller.cpp"
QML = ROOT / "qml/Main.qml"


def test_system_output_switch_has_distinct_read_only_qml_property():
    header = HEADER.read_text(encoding="utf-8")
    source = SOURCE.read_text(encoding="utf-8")
    assert "Q_PROPERTY(bool outputEnabled READ outputEnabled WRITE setOutputEnabled NOTIFY enabledChanged)" in header
    assert "void setOutputEnabled(bool enabled);" in header
    assert "[[nodiscard]] bool outputEnabled() const noexcept;" in header
    assert "bool VoicePlaybackController::outputEnabled() const noexcept { return enabled_; }" in source


def test_system_output_switch_persists_to_user_settings():
    source = SOURCE.read_text(encoding="utf-8")
    assert 'userVoiceSettings.value(QStringLiteral("voice.enabled"), enabled_).toBool()' in source
    setter = re.search(r"bool VoicePlaybackController::setEnabled\(bool enabled\)\s*\{(?P<body>.*?)\n\}", source, re.S)
    assert setter
    body = setter.group("body")
    assert 'settings.setValue(QStringLiteral("voice.enabled"), enabled)' in body
    assert "settings.sync();" in body
    assert "settings.status() != QSettings::NoError" in body
    assert body.index("settings.sync();") < body.index("enabled_ = enabled;")


def test_turning_off_system_output_stops_playback():
    source = SOURCE.read_text(encoding="utf-8")
    setter = re.search(r"bool VoicePlaybackController::setEnabled\(bool enabled\)\s*\{(?P<body>.*?)\n\}", source, re.S)
    assert setter
    body = setter.group("body")
    disabled_branch = re.search(r"if \(!enabled_\)\s*\{(?P<branch>.*?)\n    \}", body, re.S)
    assert disabled_branch
    assert "stop();" in disabled_branch.group("branch")
    assert "Голосовой вывод отключён в системных настройках" in disabled_branch.group("branch")


def test_profile_permission_revocation_stops_active_speech():
    source = SOURCE.read_text(encoding="utf-8")
    callback = re.search(
        r"connect\(profile_,\s*&ProfileController::profileChanged,\s*this,\s*\[this, updateProfileVoiceStatus\]\(\)\s*\{(?P<body>.*?)\n        \}\);",
        source,
        re.S,
    )
    assert callback
    body = callback.group("body")
    assert "!profile_->speechEnabled()" in body
    assert "stop();" in body
    assert "Голосовые ответы отключены в профиле ассистента" in body


def test_settings_page_exposes_both_profile_and_system_permission_switches():
    qml = QML.read_text(encoding="utf-8")
    assert 'Text { text: "Голосовые ответы в профиле"' in qml
    assert "checked: profileController.speechEnabled" in qml
    assert 'Text { text: "Системный движок TTS"' in qml
    assert "checked: voiceController !== null && voiceController.outputEnabled" in qml
    assert "voiceController.outputEnabled = checked" in qml
    assert "enabled: voiceController !== null" in qml


def test_existing_tts_test_and_stop_controls_remain_guarded():
    qml = QML.read_text(encoding="utf-8")
    assert "voiceController !== null && voiceController.enabled && !voiceController.speaking" in qml
    assert "enabled: voiceController !== null && voiceController.speaking" in qml
    assert "onClicked: voiceController.stop()" in qml


def test_failed_settings_write_can_restore_switch_to_actual_controller_state():
    header = HEADER.read_text(encoding="utf-8")
    source = SOURCE.read_text(encoding="utf-8")
    assert "Q_INVOKABLE bool setEnabled(bool enabled);" in header
    setter = re.search(r"bool VoicePlaybackController::setEnabled\(bool enabled\)\s*\{(?P<body>.*?)\n\}", source, re.S)
    assert setter
    body = setter.group("body")
    assert "return false;" in body
    assert "return true;" in body


def test_output_property_setter_notifies_qml_after_persistence_failure():
    source = SOURCE.read_text(encoding="utf-8")
    setter = re.search(r"void VoicePlaybackController::setOutputEnabled\(bool enabled\)\s*\{(?P<body>.*?)\n\}", source, re.S)
    assert setter
    body = setter.group("body")
    assert "if (!setEnabled(enabled)) emit enabledChanged();" in body


def test_settings_page_persists_profile_permission_changes():
    qml = QML.read_text(encoding="utf-8")
    assert 'target: profileController' in qml
    assert "function onSaved()" in qml
    assert 'text: "Сохранить настройки профиля"' in qml
    assert "profileController.saveProfile()" in qml
    assert "window.profileSaveStatusText = profileController.lastError" in qml
