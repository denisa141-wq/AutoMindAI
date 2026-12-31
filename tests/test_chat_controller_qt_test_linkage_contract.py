from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CMAKE = ROOT / "CMakeLists.txt"
SOURCE = ROOT / "src/gui/chat_controller.cpp"


def test_chat_controller_qt_test_compiles_devagent_control_client_sources():
    source = CMAKE.read_text(encoding="utf-8")
    start = source.index("add_executable(chat_controller_qt_test")
    end = source.index("add_test(NAME chat_controller_qt_test", start)
    target = source[start:end]
    assert "src/gui/devagent_control_client.cpp" in target
    assert "src/gui/devagent_control_client.hpp" in target


def test_chat_controller_uses_explicit_learning_job_type_imports():
    source = SOURCE.read_text(encoding="utf-8")
    start = source.index("void ChatController::initializeDevAgentApsdsIntegration()")
    body = source[start : start + 900]
    for name in (
        "BackgroundJobOutcome",
        "LearningJob",
        "LearningJobExecution",
        "LearningJobKind",
    ):
        assert f"using automind::learning::{name};" in body
