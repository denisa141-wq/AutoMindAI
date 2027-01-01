# AutoMindAI Android — audit and bridge plan
Date: 2026-12-26
Repository: /home/ubuntu/AutoMindAI
Purpose: make Android the primary user-facing home of AutoMindAI, with server-side orchestration and a useful local/offline mode.

## Executive status
The Android project is an existing hybrid-chat MVP, not yet the primary complete AutoMindAI application. It has a real Android app, local GGUF inference, cloud/local chat, secure settings, device telemetry, a WebSocket client, and partial audio building blocks. The key end-to-end bridges (account identity, authenticated voice, conversation orchestration, durable offline sync, server memory, Qwen3-TTS streaming, and mobile avatar) are not complete.

Status labels below mean:
- IMPLEMENTED: source and tests/docs exist; runtime/device operation is not implied unless separately tested.
- PARTIAL: building blocks exist but the complete user flow is not connected.
- MISSING: no verified Android implementation found in this audit.
- NOT VERIFIED: requires build, test, deployment or device execution.

## 1. What exists

### Android application
- IMPLEMENTED: Kotlin/Java app, launcher activity, chat UI, ECU binary inspector.
- IMPLEMENTED: minSdk 26, targetSdk 36, compileSdk 37, Java 17.
- IMPLEMENTED: arm64-v8a and x86_64 native packaging configuration.
- IMPLEMENTED: Android Keystore AES-GCM credential storage component.
- IMPLEMENTED: hardware telemetry, thermal/power snapshot and Kotlin runtime-profile policy adapter.
- IMPLEMENTED: Android microphone permission and foreground AudioRecord capture primitive.
- IMPLEMENTED: Russian Android SpeechRecognizer input and Android TextToSpeech output.
- IMPLEMENTED: bounded PCM16LE audio contract and binary WebSocket frame sender.
- IMPLEMENTED: tests exist for chat socket, audio contract/recorder, model policy/download, telemetry, runtime policy and security store.
- NOT VERIFIED: current APK build, install, startup, permissions, microphone and audio playback on a physical phone.

### Local AI
- IMPLEMENTED: llama.cpp JNI runtime pinned to a specific upstream commit.
- IMPLEMENTED: GGUF download/install/checksum workflow for Qwen2.5-1.5B-Instruct Q4_K_M.
- IMPLEMENTED: conservative memory admission and native model lifecycle serialization.
- PARTIAL: local inference is bounded and synchronous, up to 256 output tokens; no token streaming or mid-generation cancellation.
- MISSING: verified Qwen3 mobile model path. Current shipped/model policy is Qwen2.5, not Qwen3.
- NOT VERIFIED: real inference, peak RAM, latency, heat and battery on target phones. GPU/NPU acceleration is not implemented/claimed.

### Server voice components
- IMPLEMENTED: tools/android_audio_gateway.py and tools/audio_session_protocol.py are present.
- IMPLEMENTED: gateway protocol core has fail-closed injected bearer verifier/transcriber, PCM assembly, bounded audio, Faster-Whisper worker integration and cleanup tests.
- IMPLEMENTED: tools/whisper_stt_worker.py and associated test files are present.
- IMPLEMENTED: tools/qwen3_tts_worker.py and its contract test are present.
- PARTIAL: gateway cannot accept production sessions until a real identity-provider BearerTokenVerifier is injected and deployed behind trusted TLS.
- PARTIAL: gateway returns transcript events but does not yet feed them into the conversation orchestrator.
- MISSING: Android account-session adapter/token refresh and end-to-end UI wiring for the audio gateway.
- MISSING: Qwen3-TTS streaming client and AudioTrack playback on Android.

### Network and server integration
- IMPLEMENTED: Android OkHttp WebSocket client restricted to wss://, with bounded message and pending-audio queue sizes.
- PARTIAL: chat WebSocket message schema is generic and server adapter compatibility is not verified.
- MISSING: unified account/device pairing, token issuance/refresh/revocation lifecycle on Android.
- MISSING: durable local outbox/inbox and safe reconnect/replay protocol in Android.
- MISSING: confirmed route from mobile messages/transcripts to the canonical conversation orchestrator.
- MISSING: Android integration with server-side PostgreSQL/Qdrant through authenticated application APIs. The phone must not connect directly to database ports.

### Memory, avatar and agent control
- PARTIAL: server project contains memory, orchestration, resource policy and agent subsystems, but the Android app has no verified end-to-end mobile APIs for them.
- MISSING: Android 3D avatar runtime and emotional state/viseme integration. AndroidSpeechPresentationContract is serialization only, not a live avatar connection.
- MISSING: mobile control surface for agent lifecycle, tasks, approvals and status.
- MISSING: durable offline knowledge/diagnostic event queue with conflict resolution and sync cursor.

## 2. Target architecture and bridge boundaries

Android must be the primary user interface, not a thin remote terminal. The phone owns presentation, user interaction, secure local credentials, local cache/outbox and capability-aware fallback. The server owns canonical account identity, orchestration, long-term memory, shared agent state, cloud models and heavy speech inference.

Android -> HTTPS/WSS API Gateway:
- Pairing/login; short-lived access token and refresh rotation.
- Conversation request/response and streaming events.
- Audio session start/chunk/end/cancel and transcript event.
- TTS stream request/audio frames/metadata.
- Memory query/update API; no direct DB access.
- Task/agent control and status events.
- Sync batch upload/download with idempotency keys and cursors.

Gateway -> server core:
- Verify token signature, issuer, audience, expiry, revocation and device/session binding.
- Convert authenticated request into canonical principal/context.
- Route text and transcripts to conversation orchestrator.
- Route memory operations through approved memory service.
- Dispatch speech to Faster-Whisper/Qwen3-TTS workers.
- Publish normalized events to the mobile session.
- Apply per-account authorization, quotas, payload bounds and audit policy.

Android local layer:
- Room/SQLite encrypted or app-private durable journal/outbox.
- Keystore-protected credentials; never store API keys in plain preferences.
- Local llama.cpp provider behind common ChatModel interface.
- Android TTS fallback until Qwen3-TTS stream is available.
- Offline queue with idempotent replay, retry/backoff and conflict policy.
- Runtime governor driven by RAM, thermal, battery, network and foreground state.

## 3. Bridge plan — ordered implementation gates

### B0 — Baseline and preservation
- Check Git working tree, branch and untracked files.
- Create timestamped backup of Android source/config and relevant server gateway files.
- Record toolchain availability and current baseline test/build results.
- No source edits until baseline and backup are established.
Acceptance: reproducible baseline and recoverable backup. Current status: NOT VERIFIED.

### B1 — API and identity contract
- Define versioned OpenAPI/WebSocket schemas shared by Android and server.
- Implement real account login/pairing and device registration.
- Issue short-lived scoped tokens; refresh rotation, revocation and logout.
- Inject production verifier into audio gateway; fail closed by default.
- Bind every request to authenticated account/device/session, never trust client account IDs.
Acceptance: contract tests, invalid/expired/revoked token tests, account isolation tests. Status: PARTIAL; production identity adapter absent.

### B2 — Unified conversation bridge
- Replace the generic optional socket payload with a versioned event envelope.
- Route text, transcript, assistant deltas, tool status and errors through canonical orchestrator.
- Add request IDs, conversation IDs, sequence numbers, cancellation and reconnect semantics.
- Preserve HTTPS/local inference fallback when server unavailable.
Acceptance: Android-to-server-to-orchestrator round trip, ordering, duplicate suppression and reconnect tests. Status: PARTIAL.

### B3 — End-to-end Faster-Whisper
- Implement Android token provider and authenticated WSS session.
- Wire AudioRecord lifecycle to audio.start, binary PCM16LE chunks, audio.end/cancel.
- Enforce permission, foreground lifecycle, 16 kHz mono, 30-second/960 KB cap and queue backpressure.
- Receive transcript event, validate request/session IDs and submit transcript to the same conversation pipeline.
- Keep Android SpeechRecognizer as fallback until gateway path is production verified.
Acceptance: protocol integration tests plus real device microphone/network tests. Status: PARTIAL; capture and gateway core exist, bridge missing.

### B4 — Qwen3-TTS streaming
- Define provider-neutral TTS interface and versioned audio stream contract.
- Adapt server qwen3_tts_worker to authenticated gateway and chunked response.
- Implement Android streaming receiver and AudioTrack playback, cancellation and buffer control.
- Preserve Android TextToSpeech fallback.
- Add language, voice, rate, emotion/prosody metadata only where supported by model/runtime.
Acceptance: first audio latency, uninterrupted playback, cancellation, reconnect and Russian voice quality tested. Status: PARTIAL server worker; Android stream missing.

### B5 — Durable offline-first mobile state
- Add Room/SQLite schema for conversations cache, outbox, inbox, sync cursor and task state.
- Encrypt sensitive local records or use app-private storage with Keystore-managed keys.
- Use WorkManager/foreground service according to Android background policy.
- Add idempotency keys, bounded retries, exponential backoff, dead-letter handling and conflict rules.
- Resume after process death/reboot without duplicate messages.
Acceptance: airplane-mode, process-kill, reboot, expired-token, low-storage and replay tests. Status: MISSING.

### B6 — Memory and agent bridge
- Expose authenticated memory APIs over gateway; PostgreSQL/Qdrant remain server-side.
- Sync only approved compact cache to phone; support offline drafts and queued memory updates.
- Expose agent/task list, status, cancel/pause/resume and approval flows.
- Enforce per-user authorization and audit trail.
Acceptance: memory and task flows work online/offline and respect account isolation. Status: MISSING on Android.

### B7 — Local model and resource governor
- Keep current llama.cpp path as first local implementation; add provider abstraction.
- Evaluate Qwen3-compatible mobile model only after device RAM/latency benchmarks.
- Add streaming decode/cancellation and lifecycle-safe native handle ownership.
- Re-evaluate workload policy on thermal, memory, battery and power events; enforce it in actual workloads.
- Keep GPU/NPU disabled until a backend is installed and benchmarked.
Acceptance: API 26+ compatibility, arm64 device benchmarks, no OOM/leaked native contexts. Status: PARTIAL.

### B8 — Mobile avatar and emotion
- Start with lightweight 2D avatar/status animation for API 26 baseline.
- Define emotion state contract shared with server assistant response.
- Add 3D avatar only on devices meeting graphics/memory capability gates.
- Connect TTS timing/visemes only when actual phoneme alignment is available; Android TTS range callbacks are not phoneme visemes.
Acceptance: stable low-power fallback and synchronized speech/avatar tests. Status: MISSING.

### B9 — Release hardening
- Manifest/exported component audit, deep-link and intent validation.
- TLS, certificate validation, token storage/rotation, backup/restore and privacy review.
- Dependency/SBOM/license review; native ABI and API 26 checks.
- Unit, integration, instrumentation, upgrade, process-death and physical-device matrix.
- Signed release build, staged rollout and rollback plan.
Acceptance: all mandatory CI checks pass and real device matrix is recorded. Status: NOT VERIFIED.

## 4. Important design decisions
1. Android is the primary home/UI; server is the trusted compute and canonical state layer.
2. Never connect Android directly to PostgreSQL or Qdrant.
3. Do not remove SpeechRecognizer/TextToSpeech fallbacks until replacements pass end-to-end tests.
4. Do not change C++17 Android native build to C++20 merely to match the server. First prove NDK/llama.cpp compatibility and create a narrow JNI boundary.
5. Keep the current Qwen2.5 model as a working baseline; Qwen3 mobile selection requires a separate compatibility and memory benchmark.
6. Do not claim offline autonomy until local chat, local durable state, queued writes and restart recovery pass device tests.
7. Do not claim a mobile 3D avatar or lip sync from serialization contracts alone.

## 4.1. WebSocket chat transport hardening

Android ChatSocketClient now sends a bearer token in the Authorization header, stores that credential under a dedicated Android Keystore alias, and retries transient failures at most five times with 1/2/4/8/16-second backoff. HTTP 401/403 stops retry to avoid replaying a rejected credential. Manual disconnect invalidates pending retries and stale callbacks. The implementation and remaining server-side identity contract are documented in `docs/ANDROID_CHAT_WEBSOCKET_AUTH_RU.md`.

This does not create a production chat WebSocket backend. The audio and device gateways have different protocols and must not be reused as a generic chat endpoint. Production remains blocked on a real identity-provider adapter and a server chat endpoint that binds conversations to the authenticated principal.

## 5. Verification snapshot
- File/config/source inspection: performed for Android module, audio gateway docs, protocol, compatibility and worker/test file inventory.
- Relevant Android unit test source files: present.
- Relevant server voice test source files: present.
- Actual Android Gradle unit tests: NOT RUN in this audit.
- APK assembly: NOT RUN.
- Server voice pytest suite: NOT RUN.
- Device/emulator tests: NOT RUN.
- Git status/branch/diff: NOT CHECKED.
- Production gateway deployment/identity adapter: NOT VERIFIED.
- Unreal Engine 5.6 Editor Runtime: NOT APPLICABLE to Android Gradle build; skipped by design.
- GitHub push/PR/merge: NOT ATTEMPTED.

## 6. Immediate next work
1. Establish Git state and create backup before any code changes.
2. Run baseline Android tests and APK build; resolve existing failures first.
3. Trace the server identity/account-session implementation and define the real Android token contract.
4. Complete B1 and B2 before enabling B3 voice UI.
5. Implement B3 Faster-Whisper end-to-end.
6. Implement B4 Qwen3-TTS streaming with Android TTS fallback.
7. Add B5 durable offline state before calling Android the autonomous primary home.
