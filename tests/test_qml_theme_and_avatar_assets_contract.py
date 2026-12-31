from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_qml_theme_is_registered_as_a_module_singleton():
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    theme = (ROOT / "qml/AutoMindTheme.qml").read_text(encoding="utf-8")

    assert "pragma Singleton" in theme
    assert "QT_QML_SINGLETON_TYPE TRUE" in cmake
    assert "QT_RESOURCE_ALIAS AutoMindTheme.qml" in cmake


def test_speaking_avatar_sprite_resource_contract():
    sprite = ROOT / "assets/assistant_portrait_speaking.jpg"
    data = sprite.read_bytes()
    assert data.startswith(bytes.fromhex("ffd8")) and data.endswith(bytes.fromhex("ffd9"))
    # The former file was a truncated 4.1 KB JPEG; the replacement is a
    # decodable 4-frame sprite strip, verified by the Qt image test target.
    assert len(data) > 8_000

    qml = (ROOT / "qml/Main.qml").read_text(encoding="utf-8")
    assert qml.count('source: "qrc:/qt/qml/AutoMindAI/assistant_portrait_speaking.jpg"') == 2
    assert qml.count("frameWidth: 80") >= 2
    assert qml.count("frameHeight: 73") >= 2
