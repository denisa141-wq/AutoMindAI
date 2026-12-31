"""Static regression checks for the Stage34 Qt Quick UI hardening."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
MAIN_QML = ROOT / "qml" / "Main.qml"
CMAKE = ROOT / "CMakeLists.txt"


def _main_qml() -> str:
    return MAIN_QML.read_text(encoding="utf-8")


def test_multimedia_header_has_no_hidden_nullable_controller_bindings():
    qml = _main_qml()
    # The controllers are deliberately nullptr when Qt Multimedia is unavailable.
    # Old invisible header controls still evaluated their bindings and dereferenced
    # those null context properties. The active dashboard controls are null-guarded.
    assert "visible: false" not in qml
    assert "text: speechRecognitionController.listening ?" not in qml
    assert qml.count("onClicked: voiceController.stop()") == 1
    assert "enabled: voiceController !== null && voiceController.speaking" in qml


def test_component_health_mapping_is_case_insensitive_and_catches_unavailable_states():
    qml = _main_qml()
    match = re.search(
        r"function componentStatusHealthy\(status\)\s*\{(?P<body>.*?)\n    \}",
        qml,
        flags=re.DOTALL,
    )
    assert match, "componentStatusHealthy helper is missing"
    body = match.group("body")
    assert ".toLowerCase()" in body
    for marker in ("ошиб", "не удалось", "недоступ", "не найден", "не настроен", "отключ"):
        assert marker in body
    assert "componentStatusHealthy(speechRecognitionController.status)" in qml
    assert "componentStatusHealthy(voiceController.status)" in qml


def test_status_does_not_claim_devagent_is_connected_from_configuration_alone():
    qml = _main_qml()
    assert 'chatController.devAgentConfigured ? "Настроен" : "Не настроен"' in qml
    assert 'chatController.devAgentConfigured ? "Подключён"' not in qml


def test_classic_portrait_uses_existing_speaking_sprite_when_assistant_is_active():
    qml = _main_qml()
    sprite_blocks = re.findall(r"AnimatedSprite\s*\{([^}]+)\}", qml, flags=re.DOTALL)
    assert len(sprite_blocks) >= 2, "main and dock speaking sprites should both exist"
    for block in sprite_blocks:
        assert 'assistant_portrait_speaking.jpg' in block
        assert "frameWidth: 80" in block
        assert "frameHeight: 73" in block
        assert "frameCount: 4" in block
        assert "running: visible" in block
        # AnimatedSprite inherits Item, not Image; it has no Image.status property.
        assert not re.search(r"\bstatus\s*:", block)
        assert not re.search(r"\bstatus\s*===\s*Image\.Ready", block)
    assert "readonly property bool assistantPresentationActive" in qml
    assert "window.assistantPresentationActive" in qml


def test_portrait_animation_respects_reduced_performance_mode():
    qml = _main_qml()
    assert qml.count("playing: visible && !avatarController.reduceAnimationRate") >= 3
    assert qml.count("frameRate: avatarController.reduceAnimationRate ? 2 : 8") == 2


def test_compact_layout_preserves_navigation_and_status_controls():
    qml = _main_qml()
    assert "minimumWidth: 1040" in qml
    assert "minimumHeight: 720" in qml
    assert "readonly property bool compactLayout: width < 1280" in qml
    assert "window.compactLayout ? 216 : AutoMindTheme.sidebarWidth" in qml
    assert "window.agentPanelExpanded ? (window.compactLayout ? 252 : 304) : 54" in qml
    assert 'NavButton { label: "Диагностика"' in qml
    assert 'NavButton { label: "Резервные копии"' in qml
    assert 'NavButton { label: "Настройки"' in qml


def test_speaking_sprite_is_packaged_in_the_qml_resource_bundle():
    cmake = CMAKE.read_text(encoding="utf-8")
    assert "assets/assistant_portrait_speaking.jpg" in cmake
    assert 'RESOURCE_PREFIX /qt/qml' in cmake
    assert (ROOT / "assets" / "assistant_portrait_speaking.jpg").is_file()
    assert (ROOT / "assets" / "assistant_portrait_tech.gif").is_file()
