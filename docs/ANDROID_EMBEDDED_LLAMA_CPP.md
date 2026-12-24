# Android embedded llama.cpp runtime

## Current implementation

- llama.cpp is pinned to commit `cd2112da81ab533ee19315bb1dc94c128f368a44`.
- Android native build targets `arm64-v8a` and `x86_64`; arm64-v8a is the production-device ABI and x86_64 is used by the CI emulator.
- GPU offload is explicitly disabled (`n_gpu_layers = 0`); the selected backend is CPU.
- Kotlin and JNI both verify the GGUF `GGUF` magic header before native model loading; Kotlin also rejects files outside the configured 4-byte to 2.5-GB size range. This is container validation, not a proof that model tensors are valid.
- JNI initializes the llama.cpp backend once, loads a GGUF model, creates a bounded context, tokenizes the prompt, decodes tokens and returns bounded generated text.
- Kotlin serializes load/generate/unload operations and uses a process-wide ownership lock because the JNI bridge holds one process-global model/context.
- The Qwen2.5 Instruct request is formatted as ChatML. User-supplied spellings of special tokens are escaped before llama.cpp special-token parsing to prevent message-boundary injection.
- Generation is synchronous and bounded to 256 output tokens; it is not token-streaming and has no mid-generation cancellation callback.
- `EmbeddedLocalModelManager` applies a conservative memory admission policy and catches native load/generation failures so the configured fallback can continue.

## Not yet implemented / not yet validated

- Streaming token delivery and cancellation during native decoding are not implemented.
- The ChatML prompt formatter is specific to the installed Qwen2.5 Instruct GGUF; switching model families requires a model-specific template or the model's GGUF chat template.
- CI verifies compilation and contract/unit tests, not inference quality or memory behavior on a physical Android device.
- No physical-device native inference, latency, thermal-throttling or peak-RAM test has been completed.
- GPU/NPU inference is not claimed.
- The preflight RAM/file-size checks are admission heuristics, not a proof that a model fits.
- Unreal Engine 5.6 Editor Runtime is outside this Android validation.

## Build requirements

Android NDK, CMake 3.22.1 and network access to fetch the pinned llama.cpp source are required. The CI Android runner must have the configured NDK/CMake packages available.
