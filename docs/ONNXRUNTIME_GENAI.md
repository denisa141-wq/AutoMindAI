# ONNX Runtime GenAI local chat provider

AutoMindAI can optionally build an ONNX Runtime GenAI-backed implementation of
`IModelProvider`. It is separate from the lower-level ONNX Runtime DirectML
inference adapter: GenAI supplies tokenizer handling, chat templates, the
generation loop, sampling and KV-cache management.

## Build integration

The provider is disabled by default. To enable it, install a matching ONNX
Runtime GenAI C++ SDK and its runtime dependencies, then configure CMake with:

```powershell
$env:ONNXRUNTIME_GENAI_ROOT = "C:\path\to\onnxruntime-genai"
cmake -S . -B build -DAUTOMINDAI_ENABLE_ONNXRUNTIME_GENAI=ON
cmake --build build --config Release
```

The SDK root must contain `include/ort_genai.h` and a compatible import
library named `onnxruntime-genai` (or `onnxruntime_genai`). GenAI 0.20.0
also requires the matching ONNX Runtime 1.32.0 native runtime; deploy
`onnxruntime.dll` and the GenAI runtime DLL together beside the application.
For DirectML, use an ONNX Runtime distribution that includes the DirectML
execution provider and its runtime dependencies. Do not mix GenAI and ONNX
Runtime versions from different release baselines.

## Model directory

The default config points to `../models/onnxruntime-genai` relative to the
configuration file. This places models in the application-level `models`
directory beside `config/`. Override this path with an absolute path when
needed.

Set `model_directory` to a directory containing a valid
`genai_config.json` and all model, tokenizer and chat-template assets
required by that model. A plain ONNX file is not a complete GenAI model
package.

## Execution provider

The configured execution provider is passed to the GenAI model configuration.
The default is `auto`. AutoMindAI validates the model package, checks available
system RAM and only selects DirectML when a platform adapter has positively
validated GPU compute support and the dedicated GPU memory meets the safety
margin. Otherwise it selects CPU when system RAM is sufficient. If neither
path meets the safety margin, startup is rejected with a diagnostic. To
preserve the provider declared by the model package, set `follow_config`.
You can also explicitly select `dml` (mapped to `DmlExecutionProvider`),
`cpu`, or another provider name supported by the installed GenAI build. DirectML device selection is passed as the `device_id`
provider option. The DirectML GenAI runtime must be built with DML support. If
the installed SDK or model package uses a different provider option contract,
initialization fails and the provider reports the error rather than silently
selecting a different backend.

## Safety and fallback

The local model catalog discovers candidate packages and validates the presence
of `genai_config.json`, tokenizer assets and at least one ONNX graph. It reports
package size and validation diagnostics; it does not download, overwrite or
delete model files. The provider never uploads prompts or conversation history.
It is local-only.
Use it as the local provider supplied to `HybridModelProvider`; keep cloud
fallback disabled unless the user explicitly authorizes sending conversation
context to a remote service. Ollama remains an independent local provider and
can be selected instead.

## Validation limits

The default build and contract test do not require the GenAI SDK or a GPU.
A successful compile with the SDK does not prove that a particular model,
DirectML driver, GPU, or device can run it. Validate the selected model on the
target Windows hardware before enabling it as the default local provider.

The ONNX Runtime GenAI C++ API is currently documented as preview and may
change between SDK versions. The repository CI pins GenAI 0.20.0 and compiles
the provider against its Windows x64 C++ SDK. That CPU SDK job validates API
compatibility only; it does not validate the DirectML provider or GPU inference.
Pin the SDK version used for release builds.

The runtime handle is process-wide in ONNX Runtime GenAI. AutoMindAI keeps one
shared handle for the process; provider instances must not create or shut down
independent GenAI runtimes.
