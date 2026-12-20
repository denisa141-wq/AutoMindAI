# Android embedded llama.cpp runtime

## Current implementation

- llama.cpp is pinned to commit `cd2112da81ab533ee19315bb1dc94c128f368a44`.
- Android native build targets `arm64-v8a` only.
- GPU offload is explicitly disabled (`n_gpu_layers = 0`); CPU is the only selected backend.
- JNI currently initializes the backend, loads a GGUF file and creates a bounded context.
- Kotlin exposes model load/unload lifecycle and a conservative GGUF preflight policy.

## Not yet implemented / not yet validated

- Tokenization, prompt formatting, decode loop and text generation are not exposed yet.
- GGUF document-picker/import UI and persistent model management are not yet wired into MainActivity.
- No Qwen model weights are bundled in the APK.
- No device-side native build or physical-device memory/performance test has been completed.
- GPU/NPU inference is not claimed.
- The preflight RAM/file-size checks are admission heuristics, not a proof that a model fits.

## Build requirements

Android NDK, CMake 3.22.1 and network access to fetch the pinned llama.cpp source are required. The CI Android runner must have the configured NDK/CMake packages available.
