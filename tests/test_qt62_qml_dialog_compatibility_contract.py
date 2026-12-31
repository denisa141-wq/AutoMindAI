from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
MAIN_QML = ROOT / "qml" / "Main.qml"
MAIN_CPP = ROOT / "src" / "gui" / "main.cpp"


def test_qt62_folder_and_confirmation_dialogs_use_supported_apis() -> None:
    qml = MAIN_QML.read_text(encoding="utf-8")
    main_cpp = MAIN_CPP.read_text(encoding="utf-8")

    assert "import QtQuick.Dialogs" in qml
    assert "FileDialog {" in qml
    assert "FolderDialog {" not in qml
    assert "MessageDialog {" not in qml
    assert "Dialog {" in qml
    assert "standardButtons: DialogButtonBox.Yes | DialogButtonBox.No" in qml
    assert "backupSourceFolderDialog.open()" in qml
    assert "backupDestinationFolderDialog.open()" in qml
    assert "artifactRegistryFolderDialog.open()" in qml

    for name in (
        "backupSourceFolderDialog",
        "backupDestinationFolderDialog",
        "artifactRegistryFolderDialog",
    ):
        assert f'QStringLiteral("{name}")' in main_cpp


def test_qt62_animated_image_does_not_use_qt612_only_loops_property() -> None:
    qml = MAIN_QML.read_text(encoding="utf-8")
    assert "loops: AnimatedImage.Infinite" not in qml
    assert "loops: AnimatedSprite.Infinite" in qml
