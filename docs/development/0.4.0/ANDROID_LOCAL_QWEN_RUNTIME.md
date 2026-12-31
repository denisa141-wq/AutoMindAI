# Android local Qwen / llama.cpp runtime

## Current implementation boundary

The Android app contains a JNI bridge to llama.cpp and a GGUF admission policy. The JNI path loads a GGUF file from app-accessible storage, creates a CPU context, and performs bounded synchronous generation. This is a local inference foundation, not proof that a Qwen3 model runs on a particular phone.

The selected GGUF must be a compatible Qwen3 instruct model and must fit the device's memory budget. A model file is not bundled in the APK.

## Build dependency

The default CMake configuration fetches the pinned llama.cpp revision:
`bc098c3cf0aac93e57e9bda9d95e2456acf88894`.

For an offline/native build, first place a verified checkout of exactly that revision in a local directory, then configure with:
`-DAUTOMINDAI_LLAMA_CPP_SOURCE_DIR=/absolute/path/to/llama.cpp`

The local source must contain `CMakeLists.txt` and `include/llama.h`. Do not point this option at an arbitrary newer checkout: JNI API compatibility must be checked against the pinned revision.

## Runtime limitations

- CPU backend only; GPU/Vulkan/OpenCL/CUDA are disabled.
- Single active model per process, serialized JNI access.
- Generation is synchronous and bounded to 256 output tokens.
- No token streaming or cancellation API yet.
- No model download/install UI wiring was verified in this stage.
- Android Gradle/NDK build and physical-device inference have not been run in the current environment.

## Required validation before release

1. Build arm64-v8a and x86_64 with Android NDK 27.2.12479018 and CMake 3.22.1.
2. Run unit and instrumentation tests.
3. Load a known-good Qwen3 GGUF and verify multilingual prompt/response.
4. Test low-memory rejection, OOM handling, unload/reload and repeated inference.
5. Measure peak RSS, latency, thermal throttling and battery use on physical devices.
6. Verify cloud fallback after local model rejection or native load failure.

## Current provisioning status — Stage 18 (2026-12-30)

The Android settings UI is wired to `QwenModelDownload`. The app uses Android
DownloadManager for a Wi-Fi-only transfer, then stages the model in app-private
storage and checks the pinned byte length and SHA-256 before marking it ready.
The UI exposes queued progress, cancellation, retry, and verified-install status.
A `READY` download state is not evidence that native inference has succeeded.

This update supersedes the older statement above that model download/install UI
wiring was not verified. Android Gradle compilation, ARM64 packaging, JNI loading,
and physical-device inference remain unverified in the current environment.

