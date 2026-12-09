#!/usr/bin/env python3
"""Static contract checks for TTS playback -> Unreal viseme event delivery."""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
PLAYBACK = ROOT / "src/gui/voice_playback_controller.cpp"
HEADER = ROOT / "src/gui/voice_playback_controller.hpp"
MANAGER = ROOT / "src/companion/companion_process_manager.cpp"
MANAGER_HEADER = ROOT / "src/companion/companion_process_manager.hpp"


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def main() -> int:
    playback = PLAYBACK.read_text(encoding="utf-8")
    header = HEADER.read_text(encoding="utf-8")
    manager = MANAGER.read_text(encoding="utf-8")
    manager_header = MANAGER_HEADER.read_text(encoding="utf-8")

    require('#include "voice/viseme_timeline.hpp"' in playback,
            "Playback controller must use the viseme timeline generator.")
    require("VoicePlaybackController::startPlayback(" in playback and
            "const QString& text," in playback and "phonemeTimings" in playback,
            "Playback must retain synthesized text and provider phoneme timings.")
    require("audioSink_->start(&playbackBuffer_);" in playback,
            "Audio must start before playback-relative viseme events are emitted.")
    start_audio = playback.find("audioSink_->start(&playbackBuffer_);")
    start_event = playback.find("companion_->sendSpeechStarted(activeTurnId_", start_audio)
    batch_event = playback.find("companion_->sendSpeechVisemes(activeTurnId_, events", start_audio)
    require(start_event > start_audio and batch_event > start_event,
            "speech.started must precede the viseme batch after audio playback begins.")
    require("build_viseme_timeline(" in playback and "durationMs" in playback,
            "Viseme offsets must be derived from the converted playback duration.")
    require("result.phoneme_timings" in playback and "phonemeTimings," in playback,
            "Provider-supplied phoneme alignment must reach the playback timeline.")
    require("companion_->sendSpeechEnded(activeTurnId_" in playback,
            "Stopping or finishing playback must close the active speech turn.")
    require("CompanionProcessManager* companion" in header,
            "Playback controller must accept an optional companion manager.")

    require("message.sequence = ++outboundSequence_;" in manager,
            "Speech events must use monotonically increasing protocol sequence numbers.")
    for method in ("sendSpeechStarted", "sendSpeechVisemes", "sendSpeechEnded"):
        require(method in manager_header and method in manager,
                f"Companion manager is missing {method}.")
    require("server_.isAuthenticated()" in manager,
            "Speech events must only be sent over an authenticated companion connection.")

    print("TTS-to-Unreal viseme integration contract checks passed.")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except AssertionError as error:
        print(f"FAILED: {error}", file=sys.stderr)
        raise SystemExit(1)
