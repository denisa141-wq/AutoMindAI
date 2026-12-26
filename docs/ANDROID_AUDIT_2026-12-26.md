# Android audit — 2026-12-26

## Scope
Initial source and configuration audit of `/home/ubuntu/AutoMindAI/android`.
No source files were modified during this audit. No build or test result is claimed.

## Confirmed project baseline
- Kotlin/Java Android application, applicationId `com.automindai`.
- Minimum API 26; compile SDK 37; target SDK 36.
- Java bytecode target 17.
- Native Android library uses CMake 3.22.1 and NDK 27.2.12479018.
- Android native C++ is currently configured as C++17 in both Gradle flags and CMake.
- Supported packaged ABIs are arm64-v8a and x86_64.
- Gradle wrapper is absent; documented build uses Gradle 9.9.4 and JDK 17.
- Existing Android unit tests and one instrumentation smoke test are present.
- Embedded llama.cpp source is fetched by CMake at pinned commit cd2112da81ab533ee19315bb1dc94c128f368a44.

## Implemented components found
- Chat UI and local/cloud HTTP failover client.
- Secure WebSocket chat client restricted to wss://.
- Android Keystore-backed AI settings.
- GGUF download/verification/install flow and embedded llama.cpp JNI runtime.
- Android hardware telemetry and runtime profile adapter.
- PCM16LE microphone capture primitive and v1 audio control-frame codec.
- System Android SpeechRecognizer and TextToSpeech integration.
- ECU binary inspection UI.

## Gaps against the target architecture
1. Faster-Whisper ingress is not end-to-end from Android UI. The PCM recorder and audio contract exist, but MainActivity still uses Android SpeechRecognizer. Documentation states the authenticated session-token adapter and UI/session wiring are pending.
2. Qwen3-TTS 1.7B is not integrated. Current output uses Android TextToSpeech.
3. Android's local model path is a pinned llama.cpp runtime for Qwen2.5-1.5B GGUF, not Qwen3. Model download and inference are synchronous/bounded rather than streaming.
4. The Android Gradle project does not link the shared C++ orchestrator. JNI currently exposes the llama.cpp runtime only.
5. The mobile app does not directly integrate PostgreSQL/Qdrant; no mobile durable offline event queue is established by the reviewed files.
6. WebSocket chat uses an optional endpoint but production server-side authentication/schema compatibility remains documented as requiring integration verification.
7. The manifest declares a download receiver and JobService as exported=false/true respectively; intent handling and permission enforcement require a dedicated manifest/security review.
8. Native bridge uses process-global llama state. Kotlin serializes ownership with a process lock, but native lifecycle/concurrency and memory-pressure behavior still need device tests.

## Risks requiring targeted verification
- Check JNI exception paths and native state cleanup under concurrent load/unload/generate.
- Verify microphone recorder cancellation and callback lifecycle under Activity destruction, permission revocation and AudioRecord ERROR_DEAD_OBJECT.
- Ensure WebSocket authentication, token refresh, reconnect/backoff and server message schema are implemented before production use.
- Verify download receiver/job scheduling across process death, reboot, duplicate completion broadcasts and low storage.
- Validate API 26 compatibility and arm64-v8a packaging on an emulator or physical device.
- Review dependencies, exported components, cleartext policy, backup policy and credential lifecycle.

## Execution status
- Source/configuration inspection: completed for the listed Android files.
- Git working-tree status: not checked in this pass.
- Gradle unit tests: not run.
- APK assembly: not run.
- Android instrumentation: not run.
- Physical-device tests: not run.
- Unreal Engine 5.6 Editor Runtime: not applicable to this Android Gradle module; skipped by design.
- GitHub publication: not attempted.

## Next implementation order
1. Establish working-tree status and a timestamped backup before source edits.
2. Run the existing Android unit tests and APK build; record baseline failures.
3. Wire authenticated audio session/token lifecycle into AndroidPcmAudioRecorder + AndroidAudioIngressContract + ChatSocketClient, replacing platform SpeechRecognizer only after the authenticated gateway path is verified.
4. Add a provider abstraction for speech synthesis; integrate Qwen3-TTS as a separately provisioned backend with Android TTS fallback.
5. Define and implement the Android-to-server orchestrator contract, including durable offline queue and reconnect semantics.
6. Decide a tested JNI boundary for shared C++20 core; do not change the native standard until NDK/llama.cpp compatibility is built and tested.
