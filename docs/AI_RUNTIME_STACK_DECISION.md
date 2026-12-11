# AutoMindAI runtime stack decision

**Status:** Accepted architecture decision; implementation is incremental.
**Date:** 2026-12-11
**Scope:** Desktop Windows runtime, Unreal companion integration, and future Android client.
**Language/runtime baseline:** C++20/23 orchestration (C++20 remains the repository build baseline until a deliberate compiler/toolchain upgrade).

## 1. Decision

The following stack is the target architecture. Existing working modules must be preserved and adapted; this decision does not authorize a wholesale rewrite.

| Responsibility | Selected technology | Boundary |
|---|---|---|
| Russian speech recognition | Faster-Whisper, local worker | Microphone/audio capture -> normalized transcript + timestamps |
| Speech synthesis | Qwen3-TTS 1.7B VoiceDesign, local worker | Text + voice/style instructions -> PCM audio and alignment metadata when available |
| AI brain | Cloud LLM primary; local Qwen provider as offline/degraded mode | Provider-neutral C++ model interface; cloud transfer requires explicit consent |
| Structured memory | PostgreSQL | User-approved facts, profile, preferences, conversations, provenance, retention metadata |
| Semantic memory | Qdrant | Embeddings and references to canonical PostgreSQL records; never the sole source of truth |
| Orchestration | C++20/23 | Owns lifecycle, cancellation, routing, policy, resource limits and state transitions |
| Desktop/Unreal transport | Authenticated loopback WebSocket | Versioned commands, session state, audio frames, emotion/gaze/gesture and timing |
| Internal service transport | gRPC, only where justified | Typed service-to-service RPC; not a replacement for the existing Unreal WebSocket contract |

The desktop Qt/C++ application remains the host and diagnostic control plane. Unreal Engine 5.6 remains a presentation process for MetaHuman, face/body animation, camera and rendering. The Unreal companion must not gain direct ECU, shell, arbitrary-file or database privileges.

## 2. Current repository reality (do not overstate)

The current source already contains:
- Faster-Whisper local Russian push-to-talk worker and setup script. The current UX is push-to-talk with a 30-second recording cap, not continuous wake-word listening.
- Qwen3-TTS 1.7B optional local adapter/worker and explicit setup script. It is not downloaded or enabled automatically.
- A provider-neutral C++ voice interface, Canora and Piper adapters, Qt playback, MFA/viseme timing path, and Unreal viseme packet transport.
- A local-first model-provider architecture, OpenAI-compatible provider, hybrid local/cloud provider, and ONNX Runtime GenAI adapter. Cloud fallback is opt-in; conversation context can leave the device only when explicitly enabled.
- Local JSON chat history, local semantic/knowledge components, and a persistent vector index.
- An authenticated loopback WebSocket Qt-to-Unreal companion protocol with per-launch token, host-issued session ID, protocol version, sequence checks, payload-size limit, heartbeat and reconnect.

The following target items are **not yet production-integrated**:
- End-to-end chunked/streaming Qwen3-TTS audio playback. The current Qwen adapter returns a completed synthesis result; do not describe it as low-latency audio streaming until incremental audio chunks are implemented and measured.
- PostgreSQL as the canonical structured-memory database.
- Qdrant as the external semantic-vector service.
- A fully streaming microphone/STT/LLM/TTS duplex conversation with robust barge-in.
- gRPC services.
- A production MetaHuman project/Blueprint with verified face-rig curve mapping.
- Native Unreal build and PIE acceptance on a configured UE 5.6 Windows runner.

Keep this distinction in README, UI status and release notes: configured, installed, running, and validated are separate states.

## 3. Runtime topology

```text
Microphone / Text
       |
       v
Audio Capture + VAD + Turn Controller (C++)
       |
       v
Faster-Whisper Worker (local) ----> Transcript + word/segment timing
       |
       v
Conversation Orchestrator (C++)
   |        |          |
   |        |          +--> Policy / tools / diagnostics agents
   |        +--> Memory service: PostgreSQL + Qdrant
   |
   +--> Cloud LLM (primary, explicit privacy consent)
   |
   +--> Local Qwen provider (offline/degraded mode)
       |
       v
Structured response events (text, emotion, gesture, gaze, speech style)
       |
       +--> Qwen3-TTS worker -> PCM chunks -> Audio playback
       |                         |
       |                         +--> audio clock + phoneme/viseme timing
       |
       +--> WebSocket -> Unreal MetaHuman
                            |-> face backend (one writer at a time)
                            |-> body/gesture controller
                            |-> gaze, blink, idle and emotion
```

The C++ orchestrator owns the authoritative conversation-turn state and cancellation token. Workers are replaceable processes with bounded queues and explicit health states. Unreal receives presentation events only; it does not decide model routing or persist canonical memory.

## 4. Contracts and invariants

### 4.1 Conversation turn

Every turn has:
- random `turn_id` and authenticated `session_id`;
- monotonic event sequence;
- explicit states: `listening`, `transcribing`, `thinking`, `speaking`, `interrupted`, `cancelled`, `completed`, `failed`;
- cancellation propagated to LLM, TTS, playback and queued avatar events;
- bounded input/audio/text sizes and deadlines;
- no event from a stale turn may affect the current turn.

When new user speech is detected during assistant playback, the controller first cancels playback and queued speech/visemes, marks the prior turn interrupted, then starts the new capture/transcription. It must not wait for the previous LLM request to finish before accepting the new turn.

### 4.2 Streaming speech

The target TTS interface must expose incremental events, not only a final WAV:
- `audio.chunk`: turn ID, chunk sequence, codec/PCM format, sample rate, channel count, presentation timestamp and payload;
- `speech.alignment`: phoneme/viseme intervals tied to the same audio clock;
- `speech.end`: final sequence and duration;
- `speech.cancel`: cancellation acknowledgement.

Audio and face animation share one monotonic playback clock. If alignment is late or unavailable, use bounded fallback mouth motion; never let stale visemes cross turn boundaries. Backpressure must pause or cancel generation rather than allow unbounded memory growth.

### 4.3 Structured assistant events

The LLM response is parsed into validated content and presentation metadata. Suggested schema fields:
- `text`;
- `emotion` from the fixed supported enum;
- `intensity` in [0,1];
- `gesture` from an allowlisted action set;
- `gaze` from an allowlisted target set;
- `speech_style` from configured voice styles.

Treat model output as untrusted input. Unknown enum values, malformed JSON, out-of-range numbers and unsupported actions fall back to neutral safe defaults. Never execute arbitrary tool names or Blueprint function names from model text.

### 4.4 WebSocket

Preserve the existing loopback-only authenticated protocol:
- protocol version, session ID, monotonic sequence and bounded payload;
- per-launch cryptographically random token;
- host-issued session ID;
- heartbeat and bounded reconnect;
- no secrets in logs;
- explicit message types and schema versioning.

Add typed events for audio chunks, speech timing, emotion, gaze, gesture, turn interruption and health telemetry. Large audio frames must use a documented binary framing strategy or bounded chunk payloads; do not raise the existing maximum payload without a threat/throughput review.

### 4.5 gRPC

Do not add gRPC merely because it is listed in the target stack. Introduce it only for a separately deployed service that needs typed RPC, streaming, deadlines and service health. Keep local worker process protocols simple where subprocess pipes already meet requirements. WebSocket remains the Qt-to-Unreal presentation channel.

## 5. Memory design

PostgreSQL is the canonical record store. Qdrant stores embeddings and stable references to PostgreSQL records.
- User profile, explicit preferences, consent, conversation metadata and approved memory facts are structured records.
- Candidate facts require review/consent before durable personal-memory insertion.
- Every memory record carries source, creation time, confidence, visibility, retention/deletion state and provenance.
- Qdrant payload contains only the minimum metadata needed for filtering and record lookup; canonical text and permissions remain governed by PostgreSQL.
- Deletion must remove/disable the canonical record and all associated vector points; retries must be idempotent.
- Embeddings are versioned by model ID. Re-embedding must be resumable and must not silently mix incompatible dimensions.
- Local-only mode must continue to work if cloud LLM access is unavailable. Database unavailability must degrade safely without inventing recalled facts.

Migration from current local JSON/vector stores must be exportable, checksummed, restartable and reversible. Do not remove the existing stores until import verification and rollback have passed.

## 6. Provider and privacy policy

- Cloud LLM is the preferred high-capability route only when the user has enabled cloud processing and a valid credential is present.
- Local Qwen is the offline/degraded route. Model availability must be checked at runtime; configuration alone is not proof that the model is loaded.
- Do not silently upload audio, transcripts, memory or diagnostic data to cloud providers.
- Audio capture and temporary files have explicit maximum duration, deletion-on-completion/cancel and failure cleanup.
- Credentials are read from OS-protected secret storage or process environment, never committed in configuration files.
- Provider adapters report capability metadata (streaming, structured output, cancellation, context window, local/remote, supported languages) so the orchestrator can select only supported features.

## 7. Implementation plan (18 gated stages)

1. **Baseline audit:** map current interfaces, config, tests, Qt controllers and Unreal messages; record current CI state.
2. **Contracts:** define turn state machine, cancellation, structured response events and versioned protocol schemas.
3. **C++ orchestration core:** add turn coordinator, bounded task queues, deadlines and cancellation tests.
4. **STT adapter hardening:** formalize Faster-Whisper worker protocol, readiness, timeouts, transcript timing and cleanup tests.
5. **Audio capture/VAD:** add interrupt detection and configurable capture policy; preserve push-to-talk fallback.
6. **Local LLM adapter:** formalize local Qwen provider capabilities and model health/readiness.
7. **Cloud LLM adapter:** retain explicit consent and secret handling; add streaming/cancellation only where provider API supports it.
8. **Hybrid routing:** add deterministic policy for primary/fallback, privacy boundary and no accidental cloud transfer.
9. **Structured response parser:** validate emotion, gesture, gaze and speech style with safe defaults.
10. **TTS chunk contract:** introduce incremental audio events and backpressure without breaking current whole-buffer IVoiceEngine.
11. **Qwen3-TTS streaming worker:** implement and test first-audio latency, ordered chunks, cancellation and memory bounds; do not claim streaming before this gate passes.
12. **Playback clock:** unify audio, alignment and viseme timing; test pause, stop, interruption and stale-event rejection.
13. **PostgreSQL repository:** schema, migrations, transactions, indexes, backups and repository integration tests.
14. **Qdrant adapter:** collection/version policy, filtering, provenance, idempotent delete and outage behavior.
15. **Memory migration:** import existing local data, reconcile duplicates, verify counts/checksums and test rollback.
16. **WebSocket protocol extension:** add typed events and binary/chunk framing; fuzz malformed messages and test reconnect.
17. **Unreal integration:** consume turn/audio/emotion/gaze/gesture events; enforce one face-control writer; validate real MetaHuman in UE 5.6 PIE.
18. **Release audit:** Windows build, CTest, worker integration tests, security/privacy audit, long-session soak, GPU/RAM profiling and Android capability split.

Each stage must have source changes, tests and a short validation report. A stage is not complete because its documentation exists.

## 8. Required validation gates

- C++ unit tests for turn transitions, cancellation, ordering, timeout, provider failover and malformed structured events.
- Worker integration tests with real model assets on a controlled machine; mocks alone do not prove model quality.
- Russian speech test corpus covering plosives, sibilants, palatalized consonants, stress, numbers, technical automotive terms and long sentences.
- Measure time-to-first-audio, end-to-end response latency, audio underruns, alignment error, barge-in stop latency, CPU/GPU/RAM/VRAM and long-session stability.
- PostgreSQL/Qdrant restart, outage, backup/restore, migration and deletion consistency tests.
- WebSocket authentication, replay, sequence, oversized frame, malformed JSON, reconnect and stale-session tests.
- UE 5.6 native Development + Editor builds and real MetaHuman PIE validation. Documentation-only CI is not a substitute.
- Android is a separate capability profile: do not assume Windows Python workers, desktop Qwen model or full MetaHuman rendering can run on a phone.

## 9. Merge policy

Changes are developed on feature branches and submitted as draft PRs. Merge only after relevant CI checks pass, source review is complete, integration contracts remain compatible and the required runtime gates for the changed scope are satisfied. Never claim a model, database, Unreal project or hardware path is tested unless it was actually run with the required assets and environment.
