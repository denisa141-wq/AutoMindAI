# AutoMindAI 0.4.0 — local Qwen runtime stage

## Work completed
- Reviewed Android JNI llama.cpp bridge, GGUF validation, model admission policy, manager lifecycle and MainActivity fallback path.
- Confirmed MainActivity already attempts embedded local inference before the local HTTP backend and cloud fallback.
- Added an offline CMake source override: `AUTOMINDAI_LLAMA_CPP_SOURCE_DIR`. The pinned FetchContent path remains the default.
- Added validation that a supplied local llama.cpp source directory contains both `CMakeLists.txt` and `include/llama.h`.
- Added `ANDROID_LOCAL_QWEN_RUNTIME.md` describing model compatibility, offline build procedure and release validation requirements.
- No changes were made to avatar skeleton, anatomy or Skin Weights.

## Checks completed
- Memory gateway tests: 5 passed.
- Speech gateway tests: 6 passed.
- Python compileall over server sources: passed.
- CMake offline-source configuration branch: configure-only test passed using a temporary stub llama.cpp source tree and host log-library override. This validates CMake control flow only; it is not an Android build.
- Archive integrity: checked after packaging.

## Checks not completed
- Android Gradle build: blocked because Gradle wrapper cannot resolve `services.gradle.org` in the current environment.
- Android NDK compile/link: not run; Android NDK/toolchain and actual pinned llama.cpp source are not available in this environment.
- JNI API compatibility against the pinned llama.cpp source: not compiled here.
- Physical-device Qwen3 GGUF inference, memory/thermal profiling and multilingual output: not run.
- Model download/install workflow on a real device: not verified.
- UE5.6 editor/runtime and physical hardware checks: not available.

## Release status
The local inference path is present in source and wired into MainActivity's local-first fallback flow, but a working APK and real Qwen3 on-device inference are not certified by this stage. No GitHub operations were performed.

## Stage 4 — Android Faster-Whisper capture integration (2026-12-29)

Implemented in the Android source:
- Added persisted Speech Gateway HTTPS endpoint setting; bearer token remains encrypted with its dedicated Android Keystore AES/GCM alias.
- Added a separate explicit `Запись → Faster-Whisper` action. Existing Android system speech recognizer remains available as a fallback.
- Wired foreground microphone capture through `AndroidPcmAudioRecorder` (mono PCM16LE, 16 kHz, maximum 960,000 bytes / 30 seconds).
- Added graceful stop that submits the partial in-memory recording; cancel still discards it.
- Sends audio to `/v1/audio/transcriptions` off the UI thread, validates HTTPS endpoint and token, and fills the composer with the recognized Russian text for user review before sending.
- Audio bytes are not written to persistent storage and the temporary PCM array is cleared after the request completes.

Verification:
- Speech Gateway tests: 6 passed.
- Memory Gateway tests: 5 passed.
- Python compileall: passed.
- Static source checks for wiring, bounded capture, cleanup, and balanced delimiters: passed.
- Android Gradle/Kotlin build: NOT RUN successfully. `kotlinc` 1.9.0 is present, but Android SDK platform jars are absent; Gradle wrapper cannot download Gradle 9.9.4 because `services.gradle.org` is unreachable (`UnknownHostException`).
- No APK build, Android device test, or live Faster-Whisper server inference was performed.

Limitations:
- Qwen3-TTS playback is still not wired into the Android UI; existing Android system TTS remains the output path.
- Remote semantic memory remains an adapter and is not yet integrated into chat context or note synchronization.
