#!/usr/bin/env python3
"""Static regressions for composed avatar activity across STT, chat and TTS."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def main() -> int:
    bridge_h = (ROOT / "src/gui/avatar_presentation_bridge.hpp").read_text(encoding="utf-8")
    bridge_cpp = (ROOT / "src/gui/avatar_presentation_bridge.cpp").read_text(encoding="utf-8")
    main_cpp = (ROOT / "src/gui/main.cpp").read_text(encoding="utf-8")
    voice_cpp = (ROOT / "src/gui/voice_playback_controller.cpp").read_text(encoding="utf-8")

    for api in ("setListening", "setSynthesizing", "setThinking", "setSpeaking"):
        require(f"void {api}(bool active);" in bridge_h,
                f"Avatar bridge must expose {api}().")
        require(f"AvatarPresentationBridge::{api}(bool active)" in bridge_cpp,
                f"Avatar bridge must implement {api}().")

    refresh = bridge_cpp.split("void AvatarPresentationBridge::refreshActivity()", 1)[1]
    require(refresh.find("speakingRequested_") < refresh.find("synthesizingRequested_"),
            "Speaking must take priority over TTS synthesis.")
    require(refresh.find("synthesizingRequested_ || thinkingRequested_") < refresh.find("listeningRequested_"),
            "Chat/TTS thinking must take priority over microphone listening.")
    require("controller_.state().activity == activity" in bridge_cpp,
            "Activity refresh must avoid duplicate state notifications.")

    require("SpeechRecognitionController::listeningChanged" in main_cpp and
            "SpeechRecognitionController::busyChanged" in main_cpp,
            "STT listening and transcription state changes must update the avatar.")
    require("speech.busy() && !speech.listening()" in main_cpp,
            "STT startup/transcription must be represented as thinking, not listening.")
    require("avatar.setListening(speech.listening())" in main_cpp,
            "Active microphone capture must set the Listening avatar activity.")

    require("avatar_->setSynthesizing(true)" in voice_cpp and
            "avatar_->setSynthesizing(false)" in voice_cpp,
            "TTS synthesis must enter and leave the avatar Thinking state.")
    require("avatar_->setSynthesizing(false);\n    setSpeaking(false);" in voice_cpp,
            "Stopping TTS must clear synthesis and speaking activity.")

    print("Stage37 avatar activity contract checks passed.")
    return 0


if __name__ == "__main__":
    main()
