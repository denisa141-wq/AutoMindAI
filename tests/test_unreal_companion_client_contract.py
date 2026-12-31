#!/usr/bin/env python3
"""Static contract checks for the Unreal companion client.

These checks do not replace a native UE build or a live WebSocket runtime test.
They guard critical source-level protocol and lifecycle invariants in CI.
"""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
CPP = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/CompanionClientSubsystem.cpp"
HEADER = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Public/CompanionClientSubsystem.h"
FACE_CPP = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/AvatarFaceAnimationComponent.cpp"
FACE_HEADER = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Public/AvatarFaceAnimationComponent.h"
AVATAR_CPP = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/CompanionTestAvatar.cpp"
SUBSYSTEM_CPP = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/CompanionClientSubsystem.cpp"
PROCESS_CPP = ROOT / "src/companion/companion_process_manager.cpp"
PROTOCOL_CPP = ROOT / "src/companion/companion_protocol.cpp"
MAIN_CPP = ROOT / "src/gui/main.cpp"
SUBSYSTEM_HEADER = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Public/CompanionClientSubsystem.h"


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def function_body(source: str, signature: str) -> str:
    start = source.find(signature)
    require(start >= 0, f"Missing function: {signature}")
    opening = source.find("{", start)
    require(opening >= 0, f"Missing body for function: {signature}")
    depth = 0
    for index in range(opening, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[opening + 1:index]
    raise AssertionError(f"Unclosed function body: {signature}")


def main() -> int:
    source = CPP.read_text(encoding="utf-8")
    header = HEADER.read_text(encoding="utf-8")
    face = FACE_CPP.read_text(encoding="utf-8")
    face_header = FACE_HEADER.read_text(encoding="utf-8")
    avatar = AVATAR_CPP.read_text(encoding="utf-8")
    subsystem = SUBSYSTEM_CPP.read_text(encoding="utf-8")
    process = PROCESS_CPP.read_text(encoding="utf-8")
    protocol = PROTOCOL_CPP.read_text(encoding="utf-8")
    main = MAIN_CPP.read_text(encoding="utf-8")
    subsystem_header = SUBSYSTEM_HEADER.read_text(encoding="utf-8")

    connected = function_body(source, "void UCompanionClientSubsystem::HandleConnected()")
    accepted = function_body(source, 'if (Type == TEXT("auth.accepted"))')
    rejected = function_body(source, 'if (Type == TEXT("auth.rejected"))')
    reconnect = function_body(source, "void UCompanionClientSubsystem::ScheduleReconnect()")
    timeout = function_body(source, "bool UCompanionClientSubsystem::HandleHandshakeTimeout(float)")
    stop = function_body(source, "void UCompanionClientSubsystem::StopCompanion()")
    inbound = function_body(source, "void UCompanionClientSubsystem::HandleMessage(const FString& Message)")

    # Authentication is the first application frame; readiness follows a
    # validated host-issued session acknowledgement, never socket connect.
    require('SetStringField(TEXT("type"), TEXT("auth"))' in connected,
            "Socket connect must send the auth frame.")
    require("SendReady();" not in connected,
            "companion.ready must not be sent before auth.accepted.")
    require("AcceptedSession.IsEmpty()" in accepted and "AcceptedSession.Len() > 128" in accepted,
            "Host session id must be non-empty and length-bounded.")
    require(accepted.find("SessionId = AcceptedSession;") < accepted.find("SendReady();"),
            "The accepted session must be stored before companion.ready.")
    require("StopCompanion();" in rejected,
            "Rejected authentication must stop the companion and clear credentials.")

    # Protocol envelope and replay/size protections.
    require("Message.Len() > 65536" in inbound,
            "Inbound WebSocket messages must be size-limited.")
    for token in ('TEXT("protocol")', 'TEXT("session_id")', 'TEXT("sequence")',
                  'TEXT("payload")'):
        require(token in inbound, f"Inbound envelope validation missing {token}.")
    require("Sequence > 9007199254740991.0" in inbound,
            "Sequence values must stay within the exact JSON integer range.")
    require("Sequence <= static_cast<double>(LastInboundSequence)" in inbound,
            "Duplicate or replayed inbound sequence values must be rejected.")

    # Audio payloads are decoded only after metadata and exact byte-size checks.
    require('Type == TEXT("speech.audio")' in inbound and
            'FBase64::Decode(EncodedData, Pcm)' in inbound and
            'TEXT("channels"), Channels' in inbound and "Channels != 1.0" in inbound and
            "OnSpeechAudioChunk.Broadcast" in inbound,
            "The Unreal client must validate and broadcast decoded PCM audio chunks.")
    require("SpeechAudioAssembly.Append(Pcm);" in inbound and
            "Index != NextSpeechAudioChunkIndex" in inbound and
            "ExpectedSpeechAudioChunkCount != Count" in inbound,
            "PCM chunks must be assembled in strict order for one consistent turn.")
    require("MaxAssembledAudioBytes = 1024 * 1024" in inbound and
            "OnSpeechAudioReady.Broadcast(TurnId, SpeechAudioAssembly);" in inbound and
            "AssemblyTimeoutSeconds = 10.0" in source,
            "Completed PCM turns must be emitted once with bounded size and an active timeout.")
    require("SpeechAudioAssembly.Reset();" in stop and
            "ActiveSpeechAudioTurnId.Reset();" in stop and
            "SpeechAudioAssemblyTickerHandle.IsValid()" in stop,
            "Companion shutdown must discard incomplete PCM assembly state and cancel its timeout ticker.")
    require("HandleSpeechAudioAssemblyTimeout" in source and
            "AddTicker(" in inbound and
            "AssemblyTimeoutSeconds = 10.0" in source and
            "discarded incomplete speech PCM assembly after timeout" in source,
            "Incomplete PCM assembly must be cleared by an active ticker even when no further chunks arrive.")
    require('TEXT("turn_id"), StartedTurnId' in inbound and
            "ActiveSpeechAudioTurnId = StartedTurnId;" in inbound and
            "ActiveSpeechAudioTurnId.IsEmpty() || ActiveSpeechAudioTurnId != TurnId" in inbound,
            "PCM chunks must match the turn announced by speech.started.")
    require("NextSpeechAudioChunkIndex != 0 || SpeechAudioAssembly.Num() != 0" in inbound,
            "Duplicate chunk zero must not silently restart an active PCM assembly.")
    require('FSpeechAudioChunkReceived OnSpeechAudioChunk' in header and
            'const FString&, TurnId' in header and
            'OnSpeechAudioChunk.Broadcast(TurnId, Pcm' in source and
            'speech-pcm-s16le-16khz' in source,
            "The Unreal client must advertise and expose the PCM audio capability.")

    # Reconnect and authentication timeout are bounded and cancellable.
    require("FMath::Min(30.0f" in reconnect and "FMath::Pow(2.0f" in reconnect,
            "Reconnect delay must use capped exponential backoff.")
    require("bReconnectScheduled" in reconnect and "bStopping" in reconnect,
            "Reconnect must be deduplicated and disabled during shutdown.")
    require("ScheduleReconnect();" in timeout and "Socket->Close();" in timeout,
            "Handshake timeout must close the unauthenticated socket and retry.")
    require("ClearReconnectTicker();" in accepted,
            "Successful authentication must cancel a pending reconnect.")
    require("ClearHandshakeTicker();" in accepted,
            "Successful authentication must cancel the handshake timeout.")

    # Loopback-only endpoint and secret hygiene.
    require('Host != TEXT("127.0.0.1")' in source,
            "Companion endpoint must remain loopback-only.")
    require('environment.remove(QStringLiteral("AUTOMINDAI_API_KEY"));' in process,
            "The Unreal companion must not inherit the host cloud API key.")
    log_lines = [line for line in source.splitlines() if "UE_LOG" in line]
    require(not any(re.search(r"AuthToken|\btoken\b", line, re.IGNORECASE)
                    for line in log_lines),
            "Authentication token must never be written to UE logs.")

    # Shutdown must clear timers, delegates, socket and sensitive state.
    for expected in ("ClearReconnectTicker();", "ClearHandshakeTicker();",
                     "AuthToken.Reset();", "SessionId.Reset();",
                     "Socket->OnMessage().Clear();", "Socket.Reset();"):
        require(expected in stop, f"StopCompanion cleanup missing: {expected}")
    require("void StopCompanion();" in header and "bool IsConnected() const;" in header,
            "Public lifecycle API declarations are missing.")

    # Multiple speech.visemes messages for one turn must accumulate without
    # resetting the queue; offsets stay relative to the single speech.started.
    speech_started = function_body(face, 'if (Type == TEXT("speech.started"))')
    require('TEXT("playback_start_unix_ms")' in speech_started and
            "FDateTime::UtcNow()" in speech_started and
            "StartDeltaMs >= -1000.0 && StartDeltaMs <= 5000.0" in speech_started and
            "SpeechStartTime = bHasScheduledStart" in speech_started and
            "WorldNow + StartDeltaMs / 1000.0" in speech_started and
            "static_cast<float>(WorldNow)" in speech_started and
            "QueuedVisemes.Reset();" in speech_started and
            "ExpectedSpeechBatchCount = 0;" in speech_started and
            "LastSpeechBatchIndex = -1;" in speech_started,
            "A new speech turn must establish one bounded shared playback time origin and clear old events.")
    require("BatchIndex != LastSpeechBatchIndex + 1" in face and
            "ExpectedSpeechBatchCount" in face,
            "Unreal must validate ordered, same-turn viseme batches.")
    require("QueuedVisemes.Append(MoveTemp(ParsedBatch));" in face and
            "ParsedBatch.Add(MoveTemp(Queued));" in face and
            "QueuedVisemes.Num() + Events->Num() > 512" in face,
            "Unreal must append each validated batch atomically, retaining earlier events up to the 512-event limit.")
    require("LastSpeechBatchIndex = BatchIndex;" in face and
            "QueuedVisemes.Num() > 256" not in face,
            "Unreal must retain all bounded batches for the active speech turn.")

    # Emotion state must be parsed by the facial component and blended by the
    # same morph writer as speech/gaze, so independent components cannot race.
    for channel in ("joy", "sadness", "surprise", "empathy", "interest",
                    "fatigue", "motivation", "curiosity"):
        require(f'TEXT("{channel}")' in face,
                f"Facial animation component is missing emotion channel {channel}.")
    require('TryGetObjectField(TEXT("emotion"), Emotions)' in face,
            "avatar.state emotion payload must be consumed by the facial component.")
    require("Smooth(CurrentInput.Joy, TargetInput.Joy);" in face and
            'Add(TEXT("mouthFrownLeft"), CurrentInput.Sadness);' in face and
            'Add(TEXT("browDownRight"), CurrentInput.Motivation);' in face,
            "Emotion channels must be smoothed and mapped to facial morph targets.")

    # Verify the full runtime dispatch path from the WebSocket subsystem to
    # the actor and finally to the facial animation component.
    require('OnSpeechEvent.Broadcast(Message);' in subsystem and
            'Type == TEXT("speech.started")' in subsystem and
            'Type == TEXT("speech.visemes")' in subsystem and
            'Type == TEXT("speech.ended")' in subsystem,
            "The companion subsystem must broadcast all speech lifecycle events.")
    require("Client->OnSpeechEvent.AddDynamic(this, &ACompanionTestAvatar::HandleSpeechEvent);" in avatar and
            "FaceAnimation->ApplySpeechEventJson(Json);" in avatar,
            "The test avatar must subscribe to speech events and forward them to its face component.")
    speech_ended = function_body(face, 'if (Type == TEXT("speech.ended"))')
    require("bSpeechActive = false;" in speech_ended and
            "QueuedVisemes.Reset();" in speech_ended and
            "SetSpeechPose(0.f, 0.f, 0.f, 0.f, 0.f);" in speech_ended,
            "speech.ended must deactivate speech and clear the queued facial pose.")

    # Adaptive avatar quality must travel from the host policy to the
    # authenticated Unreal companion and be validated before any CVar changes.
    quality_apply = function_body(
        subsystem, "bool UCompanionClientSubsystem::ApplyAvatarQualityRecommendation(")
    quality_restore = function_body(
        subsystem, "void UCompanionClientSubsystem::RestoreAvatarQualitySettings()")
    require('Type == TEXT("avatar.quality.recommendation")' in subsystem and
            "ApplyAvatarQualityRecommendation(*PayloadPtr)" in subsystem and
            "OnAvatarQualityReceived.Broadcast(Message);" in subsystem,
            "The Unreal subsystem must dispatch validated avatar quality recommendations.")
    for cvar in ("r.ScreenPercentage", "r.Streaming.PoolSize",
                 "sg.ShadowQuality", "sg.EffectsQuality", "sg.PostProcessQuality"):
        require(f'TEXT("{cvar}")' in quality_apply,
                f"Avatar quality adapter is missing {cvar}.")
    require("PreviousQualityConsoleValues" in subsystem and
            "PreviousQualityConsoleValues.Reset();" in quality_restore and
            "if (bAvatarQualityApplied)" in subsystem,
            "Applied quality CVars must retain and restore their previous values.")
    require("bApplyChanges" in quality_apply and "if (bApplyChanges)" in quality_apply,
            "Recommendations marked apply_changes=false must not alter rendering CVars.")
    require("SetQualityUpdateRate" in face_header and
            "PrimaryComponentTick.TickInterval = 1.f / static_cast<float>(SafeRate);" in face and
            "void UAvatarFaceAnimationComponent::RestoreQualityUpdateRate()" in face and
            "PrimaryComponentTick.TickInterval = PreviousQualityTickInterval;" in face,
            "The facial animation component must enforce the recommended update rate.")
    avatar_end_play = function_body(avatar, "void ACompanionTestAvatar::EndPlay(const EEndPlayReason::Type EndPlayReason)")
    avatar_quality_handler = function_body(avatar, "void ACompanionTestAvatar::HandleAvatarQuality(const FString& Json)")
    require("if (!bApplyChanges) return;" in avatar_quality_handler and
            "ApplyProjectSpecificAvatarQuality" in avatar_quality_handler and
            "FaceAnimation->SetQualityUpdateRate" in avatar_quality_handler and
            "FaceAnimation->RestoreQualityUpdateRate();" in avatar and
            "OnAvatarQualityReceived.AddDynamic(this, &ACompanionTestAvatar::HandleAvatarQuality);" in avatar and
            "OnAvatarQualityReset.AddDynamic(this, &ACompanionTestAvatar::HandleAvatarQualityReset);" in avatar and
            "OnAvatarQualityReceived.RemoveDynamic(this, &ACompanionTestAvatar::HandleAvatarQuality);" in avatar_end_play and
            "OnAvatarQualityReset.RemoveDynamic(this, &ACompanionTestAvatar::HandleAvatarQualityReset);" in avatar_end_play,
            "The test avatar must apply animation cadence and forward MetaHuman hair/visibility mapping to Blueprint.")
    require("LatestAvatarQualityJson = Message;" in subsystem and
            "OnAvatarQualityReset.Broadcast();" in subsystem and
            "GetLatestAvatarQualityRecommendation" in subsystem_header and
            "Client->GetLatestAvatarQualityRecommendation(LatestQuality)" in avatar,
            "Late-spawned avatar actors must receive the cached current quality recommendation.")
    require("OnAvatarQualityReceived" in subsystem_header,
            "Blueprint must receive validated avatar quality state for MetaHuman-specific hair/visibility mapping.")
    require('QStringLiteral("avatar.quality.recommendation")' in process and
            "sendAvatarQualityRecommendation" in main,
            "The desktop host must send the recommendation after companion authentication.")
    require('QStringLiteral("avatar.quality.recommendation")' in protocol and
            "validAvatarQualityPayload" in protocol,
            "The companion protocol must validate the quality recommendation schema.")

    print("Unreal companion client source contract checks passed.")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except AssertionError as error:
        print(f"FAILED: {error}", file=sys.stderr)
        raise SystemExit(1)
