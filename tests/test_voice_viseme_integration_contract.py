#!/usr/bin/env python3
"""Static contract checks for TTS playback -> Unreal viseme event delivery."""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
PLAYBACK = ROOT / "src/gui/voice_playback_controller.cpp"
HEADER = ROOT / "src/gui/voice_playback_controller.hpp"
MANAGER = ROOT / "src/companion/companion_process_manager.cpp"
MANAGER_HEADER = ROOT / "src/companion/companion_process_manager.hpp"
PROTOCOL = ROOT / "src/companion/companion_protocol.cpp"


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def main() -> int:
    playback = PLAYBACK.read_text(encoding="utf-8")
    header = HEADER.read_text(encoding="utf-8")
    manager = MANAGER.read_text(encoding="utf-8")
    manager_header = MANAGER_HEADER.read_text(encoding="utf-8")
    protocol = PROTOCOL.read_text(encoding="utf-8")

    require('#include "voice/viseme_timeline.hpp"' in playback,
            "Playback controller must use the viseme timeline generator.")
    require("VoicePlaybackController::startPlayback(" in playback and
            "const QString& text," in playback and "phonemeTimings" in playback,
            "Playback must retain synthesized text and provider phoneme timings.")
    require("pendingSink->start(&playbackBuffer_);" in playback,
            "Audio playback must be started by the scheduled playback callback.")
    start_audio = playback.find("pendingSink->start(&playbackBuffer_);")
    start_event = playback.find("companion_->sendSpeechStarted(activeTurnId_, playbackStartUnixMs", 0)
    batch_event = playback.find("companion_->sendSpeechVisemes(", 0)
    require(start_event >= 0 and batch_event > start_event and start_audio > batch_event,
            "Speech start and all viseme batches must be queued before scheduled audio start.")
    require("QDateTime::currentMSecsSinceEpoch() + kSpeechPreRollMs" in playback and
            "QTimer::singleShot" in playback,
            "Audio playback must be scheduled against the same future UTC start as visemes.")
    require('QStringLiteral("playback_start_unix_ms")' in manager,
            "speech.started must carry the shared playback start timestamp.")
    require("kMaxEventsPerBatch = 64" in playback and "batchCount" in playback and
            "batchIndex" in playback,
            "Long viseme timelines must be split into indexed batches of at most 64.")
    require("build_viseme_timeline(" in playback and "512, &alignmentRejection" in playback,
            "MFA timeline generation must preserve up to 512 events and expose rejection diagnostics.")
    require("[VoiceViseme] source=" in playback and "events=" in playback and "reason=" in playback,
            "Playback must log timeline source, event count and fallback reason.")
    require("build_viseme_timeline(" in playback and "durationMs" in playback,
            "Viseme offsets must be derived from the converted playback duration.")
    require("result.phoneme_timings" in playback and "phonemeTimings," in playback,
            "Provider-supplied phoneme alignment must reach the playback timeline.")
    require("companion_->sendSpeechEnded(activeTurnId_" in playback,
            "Stopping or finishing playback must close the active speech turn.")
    require("companion_->sendSpeechAudio(activeTurnId_, companionPcm" in playback,
            "Playback must forward a resampled PCM copy to the authenticated Unreal companion.")
    require("kCompanionSampleRate = 16000" in playback and "companionPcm.append" in playback,
            "Companion audio must use bounded 16 kHz mono signed 16-bit little-endian PCM.")
    require("sendSpeechAudio" in manager_header and "pcm_s16le" in manager and
            "chunk_index" in manager and "chunk_count" in manager,
            "Companion transport must send indexed, bounded PCM audio chunks.")
    require("validSpeechAudioPayload" in protocol and "QByteArray::fromBase64" in protocol and
            "12 * 1024" in protocol,
            "Protocol must validate audio metadata, decoded length and strict Base64 chunks.")
    unreal_header = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Public/CompanionClientSubsystem.h").read_text(encoding="utf-8")
    unreal_client = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/CompanionClientSubsystem.cpp").read_text(encoding="utf-8")
    require("FSpeechAudioChunkReceived OnSpeechAudioChunk" in unreal_header and
            "FBase64::Decode(EncodedData, Pcm)" in unreal_client and
            "OnSpeechAudioChunk.Broadcast" in unreal_client,
            "Unreal must decode and expose validated PCM chunks to Blueprint consumers.")
    require("CompanionProcessManager* companion" in header,
            "Playback controller must accept an optional companion manager.")

    require("message.sequence = ++outboundSequence_;" in manager,
            "Speech events must use monotonically increasing protocol sequence numbers.")
    for method in ("sendSpeechStarted", "sendSpeechVisemes", "sendSpeechEnded"):
        require(method in manager_header and method in manager,
                f"Companion manager is missing {method}.")
    require("qint64 playbackStartUnixMs" in manager_header and
            "playback_start_unix_ms" in manager,
            "Companion speech start must carry a scheduled UTC playback timestamp.")
    require("server_.isAuthenticated()" in manager,
            "Speech events must only be sent over an authenticated companion connection.")
    require('QStringLiteral("batch_index")' in manager and
            'QStringLiteral("batch_count")' in manager,
            "Viseme packet metadata must include batch index and total batch count.")
    require("events.size() > 64" in manager and "batchCount > 8" in manager,
            "Companion transport must enforce the 64-event packet and 512-event turn limits.")
    for articulation in ("RU_DENTAL", "RU_PALATAL", "RU_SIBILANT",
                          "RU_POSTALVEOLAR", "RU_VELAR", "RU_TRILL", "RU_LATERAL"):
        require(f'QStringLiteral("{articulation}")' in protocol,
                f"Protocol validator does not accept {articulation}.")
    require('payload.contains(QStringLiteral("batch_index"))' in protocol and
            'payload.contains(QStringLiteral("batch_count"))' in protocol and
            "index >= count" in protocol,
            "The protocol codec must validate paired, bounded batch metadata.")
    require("previousEventEndMs" in protocol and "Viseme events must be ordered and non-overlapping" in protocol,
            "The desktop protocol must reject overlapping viseme intervals before delivery.")

    android_codec = (ROOT / "android/app/src/main/java/com/automindai/AndroidSpeechPresentationContract.kt").read_text(encoding="utf-8")
    require("previousEventEndMs" in android_codec and "ordered and non-overlapping" in android_codec,
            "Android and desktop must enforce the same viseme interval rule.")

    face_animation = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/AvatarFaceAnimationComponent.cpp").read_text(encoding="utf-8")
    require("LastSpeechVisemeEndMs" in face_animation and "OffsetMs < PreviousEventEndMs" in face_animation,
            "Unreal AvatarFaceAnimationComponent must reject overlap across batches.")
    require("AbortSpeechTurn();" in face_animation and "QueuedVisemes.Append(MoveTemp(ParsedBatch))" in face_animation,
            "Unreal AvatarFaceAnimationComponent must validate full batches before queue mutation.")

    face_driver = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/FaceCurveDriverComponent.cpp").read_text(encoding="utf-8")
    require("LastSpeechVisemeEndMs" in face_driver and "Offset < PreviousEventEndMs" in face_driver,
            "Unreal FaceCurveDriver must reject overlap across batches.")
    for articulation in ("RU_DENTAL", "RU_PALATAL", "RU_SIBILANT",
                          "RU_POSTALVEOLAR", "RU_VELAR", "RU_TRILL", "RU_LATERAL"):
        require(f'TEXT("{articulation}")' in face_driver,
                f"Unreal face driver does not accept {articulation}.")
    require('TEXT("playback_start_unix_ms")' in face_driver and
            "FDateTime::UtcNow()" in face_driver and "StartDeltaMs / 1000.0" in face_driver,
            "Unreal must map the shared UTC playback timestamp onto its world-time viseme clock.")

    print("TTS-to-Unreal viseme integration contract checks passed.")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except AssertionError as error:
        print(f"FAILED: {error}", file=sys.stderr)
        raise SystemExit(1)
