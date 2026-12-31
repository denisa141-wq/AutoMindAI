from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "src/gui/avatar_presentation_bridge.cpp"


def test_speaking_stop_resets_speech_level_without_discard_warning():
    source = SOURCE.read_text(encoding="utf-8")
    start = source.index("void AvatarPresentationBridge::setSpeaking(bool active)")
    end = source.index("bool AvatarPresentationBridge::setEmotion", start)
    body = source[start:end]
    assert "if (!active)" in body
    assert "static_cast<void>(controller_.set_speech_level(0.0F));" in body
