# MetaHuman companion and voice integration plan

## Decision

Keep the existing AutoMindAI C++20/Qt desktop application as the primary Windows application and automotive control plane. Do not replace the working Qt shell with Unreal Engine. Add an optional Unreal Engine 5 companion process for the photorealistic avatar.

The companion is a presentation client only. It must never own vehicle interfaces, ECU programming sessions, credentials for vehicle tools, or authority to write to a control unit. Closing or crashing the companion must not stop diagnostics or corrupt a vehicle session.

## Target topology

```text
                  AutoMindAI Qt desktop (C++20)
             diagnostics / AI orchestration / memory
                   / profile / safety approvals
                              |
                   localhost WebSocket
                 versioned JSON event protocol
                              |
                  UE5 MetaHuman companion
                  rendering / animation only
                              |
                audio-driven facial animation
             (Audio2Face integration, if supported)
```

Voice is a separate service boundary. The conversation backend owns session state and tool authorization. A realtime speech provider may supply audio and transcription; the avatar receives the approved playback audio stream and animation data. Provider credentials remain in the backend or OS-protected secret storage, never in QML assets or the UE companion.

## Why a separate UE5 process

- The current desktop application is Qt Quick and already contains diagnostics, profile, chat, memory and avatar state components.
- MetaHuman is an Unreal Engine character workflow; it is not a Qt Quick 3D model that can simply be loaded into the existing RuntimeLoader.
- Process isolation lets Qt remain usable when UE5 is unavailable, updating, or crashes.
- The same versioned event protocol can later serve a second client, including a mobile companion, without coupling automotive services to Unreal Engine.

## Components and responsibilities

| Component | Responsibility | Must not do |
|---|---|---|
| Qt host | Starts/stops companion, user settings, chat, diagnostics, safety policy | Delegate ECU write approval to avatar |
| Companion bridge | Versioned localhost IPC, health and reconnect state | Expose arbitrary shell or filesystem commands |
| UE5 companion | MetaHuman rendering, gaze, pose, expressions, lip animation | Access vehicle interfaces or provider secrets |
| Realtime voice adapter | Microphone permission, speech session, audio playback, transcript events | Trigger privileged vehicle actions without host authorization |
| Facial animation adapter | Map audio/visemes/emotion channels to MetaHuman rig | Assume arbitrary rigs have matching morph names |

## Local IPC contract v1

Transport: WebSocket bound only to loopback (127.0.0.1 / ::1). The host creates a cryptographically random session token for each launch and passes it to the child process through a protected local launch channel, not a command-line argument. The companion must authenticate before receiving events. Reject non-loopback peers, invalid tokens, oversized messages and unsupported protocol versions.

Every message is a UTF-8 JSON object with:
- `protocol`: integer, initially 1
- `type`: event name
- `session_id`: ephemeral session identifier
- `sequence`: monotonically increasing unsigned integer
- `payload`: event-specific object

Initial host-to-companion events:
- `host.hello`: protocol capabilities and avatar profile
- `avatar.state`: activity, eight bounded emotion channels, gaze target and presentation preferences
- `speech.started`: speech turn identifier and audio format metadata
- `speech.audio`: bounded audio frame payload or negotiated local audio-stream channel
- `speech.visemes`: timestamped viseme events aligned to the playback audio
- `speech.ended`: speech turn identifier
- `host.shutdown`: graceful exit request

Initial companion-to-host events:
- `companion.ready`: loaded engine/avatar/animation capabilities
- `companion.health`: state and resource/renderer warnings
- `companion.error`: stable error code and diagnostic text
- `companion.closed`: graceful shutdown acknowledgement

The companion may request presentation changes, but it cannot send diagnostic commands. The protocol intentionally has no ECU write, shell, arbitrary URL, file read, or plugin-load command.

Example state event:

```json
{
  "protocol": 1,
  "type": "avatar.state",
  "session_id": "ephemeral-session",
  "sequence": 12,
  "payload": {
    "activity": "listening",
    "emotion": {
      "joy": 0.0,
      "sadness": 0.0,
      "surprise": 0.15,
      "empathy": 0.2,
      "interest": 0.7,
      "fatigue": 0.0,
      "motivation": 0.0,
      "curiosity": 0.35
    },
    "gaze": "camera",
    "avatar_profile": "default"
  }
}
```

All floating-point animation values must be finite and clamped to [0, 1]. Unknown event types are ignored with a structured warning. The host must enforce message-size and rate limits. Reconnection creates a new session token and sends a complete state snapshot rather than replaying stale animation events.

### Timestamped viseme event contract

The host emits `speech.started` with `payload.turn_id`. It then emits one or more `speech.visemes` messages for that same turn:

```json
{
  "protocol": 1,
  "type": "speech.visemes",
  "session_id": "ephemeral-session",
  "sequence": 13,
  "payload": {
    "turn_id": "tts-turn-42",
    "batch_index": 0,
    "batch_count": 1,
    "events": [
      { "offset_ms": 0, "duration_ms": 90, "viseme": "PP", "weight": 1.0 },
      { "offset_ms": 90, "duration_ms": 120, "viseme": "aa", "weight": 0.85 },
      { "offset_ms": 210, "duration_ms": 80, "viseme": "oh", "weight": 0.9 }
    ]
  }
}
```

`offset_ms` is measured from the playback start announced by `speech.started`, not from message arrival. `duration_ms` is the viseme active interval. The supported viseme set is `sil`, `PP`, `FF`, `TH`, `DD`, `kk`, `CH`, `SS`, `nn`, `RR`, `aa`, `E`, `ih`, `oh`, `ou`, `RU_DENTAL`, `RU_PALATAL`, `RU_SIBILANT`, `RU_POSTALVEOLAR`, `RU_VELAR`, `RU_TRILL`, `RU_LATERAL`; weights are finite values in [0,1]. Each batch contains 1–64 events, offsets are limited to 30 seconds, and durations to 1–2000 ms. A multi-batch turn includes zero-based `batch_index` and total `batch_count` (maximum 8); every batch retains the same `turn_id` and absolute playback-relative offsets. The Unreal face component validates ordered batch metadata and appends each packet to the same turn queue; only `speech.started` resets the queue, and `speech.ended` closes it. The bounded queue supports up to 512 events per turn. Event intervals must be ordered and non-overlapping, including across indexed batches; malformed timing aborts the active turn rather than partially applying a batch. Events from a stale or different `turn_id` are discarded. The Qt producer derives timestamps from the same audio playback timeline; the Unreal receiver schedules them against the single start event and blends their mapped jaw/lip controls. The current mapping is a rig-neutral first pass and must be tuned against the final face rig.

## Audio and facial animation

The audio path must use the exact audio stream that is played to the user. Do not animate from unrelated text or synthetic mouth-open values. The first implementation should support:
1. TTS/realtime audio playback in the Qt host.
2. A timestamped audio-frame stream to the companion or a supported audio-driven animation adapter.
3. Viseme/blendshape output mapped through an explicit rig manifest.
4. Emotion state blended separately from speech articulation.
5. A fallback to the current Qt portrait when UE5, the avatar asset, or the animation adapter is unavailable.

NVIDIA Audio2Face is a candidate adapter, not yet a locked dependency. Before implementation is committed, verify current SDK/runtime availability, supported Unreal Engine version, supported GPU/driver requirements, redistribution terms and licensing. If any requirement is unsuitable, keep the adapter interface provider-neutral and evaluate the current NVIDIA ACE/Audio2Face successor path or a compatible viseme pipeline.

## Engine, SDK and licensing gates

- Current MetaHuman authoring is integrated into Unreal Engine 5.6 and later; the companion baseline must therefore be UE 5.6+ rather than an unspecified UE5 release.
- NVIDIA currently publishes an Audio2Face-3D Unreal plugin for UE 5.6 (and separate builds for other supported UE versions). Pin the plugin to the exact engine minor version; do not mix binaries across UE versions.
- NVIDIA's Audio2Face-3D SDK is a separate C++/Python integration option. The SDK and model weights have distinct licensing terms; verify each downloaded component before redistribution.
- MetaHuman/Epic licensing must be reviewed before shipping an AI assistant that uses a generated MetaHuman. In particular, do not use MetaHuman Creator assets or technology to train or test AutoMindAI models. If the intended product use is not clearly permitted by the applicable EULA, use a separately licensed character pipeline instead. The project must not treat a technical integration as proof of legal permission.

## Voice provider

The realtime voice provider is also an adapter. Initial target may use the OpenAI Realtime API, subject to API access, current pricing, supported transport and account configuration. The Qt/UE clients must not embed a long-lived API key. A local provider can be added later behind the same interface.

Microphone and camera are opt-in, visibly active only while permission is granted, and independently switchable. No ambient recording or background upload is permitted. The user can disable voice and retain text chat.

## Startup and failure policy

- Qt remains the primary process and starts without Unreal Engine installed.
- UE companion is optional and may be launched only when the user enables 3D mode.
- Startup timeout, failed authentication, incompatible protocol, crash and disconnect all fall back to the Qt portrait/chat UI.
- Qt owns the authoritative avatar state and resends a full snapshot after reconnect.
- Companion logs are bounded, rotated and contain no API keys, session tokens, microphone audio or personal transcripts.
- Installer must treat UE5 runtime and MetaHuman content as separately versioned/licensed deployment assets.

## Delivery sequence

### Phase A — protocol and dependency audit
- Confirm UE 5.6+ and obtain an explicit licensing review for the intended AI-assistant product use before generating or distributing a MetaHuman.
- Keep the existing avatar controller as the source of the eight emotion channels.
- Add a versioned IPC contract and capability negotiation.
- Confirm Qt WebSockets availability in the Windows build matrix.
- Verify current UE5/MetaHuman and NVIDIA animation SDK requirements before selecting exact versions.

### Phase B — Qt companion process manager
- Launch and stop the optional companion.
- Authenticate the local channel and validate message schema/limits.
- Show companion health and fall back safely.
- Add unit and Windows integration tests with a mock companion.

### Phase C — UE5 receiver and MetaHuman
- Create a minimal UE5 companion project.
- Receive state events and animate a test rig.
- Replace the test rig with the approved MetaHuman character and map its actual rig controls.

### Phase D — real voice and lip synchronization
- Add realtime voice provider adapter and permission UX.
- Stream the actual playback audio to the selected animation adapter.
- Validate latency, synchronization, interruption, reconnect and GPU fallback.

### Phase E — packaging and acceptance
- Build a Windows installer with optional companion installation.
- Test on a clean Windows 10/11 machine and supported GPU tiers.
- Keep diagnostics and safe text mode operational with UE5 removed.

## Current implementation status

Implemented in this branch: a Qt Core JSON protocol codec for the versioned companion event envelope, an allowlist of presentation-only event types, an eight-channel emotion validator, a 64 KiB message limit, numeric/session/sequence validation, and focused Qt tests. CMake includes the codec in the desktop target and registers its test when the Qt desktop dependencies are available. The test has not yet been executed in this environment; GitHub Actions must provide the build/test result.

Implemented in the current development branch:
- Qt can optionally launch the packaged Unreal companion when `companion.executable` is configured. The host supplies a per-launch random token over the child process environment; the listener remains loopback-only.
- The authenticated Qt process manager now emits sequenced `speech.started`, `speech.visemes`, and `speech.ended` messages.
- The Qt TTS playback controller derives a timeline from the converted playback-buffer duration and sends it immediately after audio playback starts. A unique speech turn id and one playback time origin are shared by every packet.
- The grapheme-to-viseme generator remains an explicitly approximate fallback for Russian and basic English.
- The voice result contract accepts phoneme tokens, offsets, durations and confidence. The timeline adapter validates timing and confidence, maps supported ARPABET/IPA phones, and rescales offsets to the actual resampled playback duration. The optional Canora worker can invoke local Russian Montreal Forced Aligner (MFA) and return IPA phone intervals.
- Aligned timelines can contain up to 512 events. Qt sends them in ordered packets of at most 64 events with `batch_index` and `batch_count`; the Unreal face component accumulates packets for the same turn without resetting the time origin. Unknown phones or invalid alignment are rejected with a diagnostic and use the explicit text fallback.
- If the Unreal companion is not configured or is disconnected, normal Qt audio playback and the existing RMS-driven Qt avatar animation continue without blocking speech.

To enable the optional process launch, set `companion.executable` in the active `config/default.ini` to the absolute path of the packaged UE companion executable. Leave it empty to keep UE disabled. The executable must contain the AutoMindAI companion plugin and run the game instance that owns `UCompanionClientSubsystem`.

Still not implemented or validated: real Russian MFA model installation/download on a target Windows system; real Canora audio alignment quality; a native UE5.6 build and live MetaHuman rig test; Audio2Face integration; installer packaging; and end-to-end playback latency measurement. The source now includes the optional Canora-to-MFA-to-viseme path and multi-packet receiver logic, but source-level CI cannot establish real audio quality or final rig behavior. The approximate text fallback must not be described as production-accurate lip sync.

The existing Qt avatar controller and eight-channel expression state remain in place. The semantic GLB morph manifest work is useful for the existing Qt path, but it is not a substitute for mapping the MetaHuman rig in Unreal Engine.

## MHR expression frame events

The host-to-Unreal protocol carries MHR expression data only after authentication. Send `avatar.mhr.expression` with `payload.coefficients` containing exactly 72 finite numeric entries. The event passes through the same v1 envelope checks as the other companion messages: protocol version, session binding, strictly increasing sequence and message-size limit. Unreal clamps accepted values to [0,1] and forwards them to `UMhrExpressionRuntimeComponent`, which selects the configured GLB morph or MetaHuman curve route. Send `avatar.mhr.expression.cleared` to release the external layer smoothly. Do not send raw unauthenticated coefficient packets or bypass the session envelope.
