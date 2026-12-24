# Voice subsystem

## Status

The branch contains the provider-neutral C++20 synthesis contract, a Canora ONNX worker with optional local Russian Montreal Forced Aligner (MFA), a Piper CLI adapter, and an optional Qt Multimedia playback controller. When Canora and Russian MFA assets are configured, MFA can produce IPA phone intervals for a timestamped viseme timeline. Long timelines are sent to Unreal in ordered packets of up to 64 events (512 per speech turn). If alignment is unavailable or rejected, the system logs the fallback source, event count and reason, then uses approximate text-timed mouth movement. Real-audio alignment and final MetaHuman rig quality still require target-machine validation.

## Design

- IVoiceEngine is the adapter boundary. Each backend reports an ID and availability and returns normalized PCM audio.
- VoiceManager prefers the configured engine and tries other available engines if synthesis fails.
- The manager validates request size, playback speed, sample rate, channel count and PCM sample range before returning audio.
- Voice synthesis is independent from the AI chat provider. Chat backends can be changed without changing the voice backend.

## Planned backend order

1. Canora Russian (vera) as the initial default candidate. Its model package and phonemizer/runtime dependencies must be installed explicitly; first-run downloads must be visible to the user.
2. Piper Russian as a lightweight offline fallback.
3. Optional Qwen3-TTS as a separately configured local expressive backend. It is not required for offline operation; Canora/Piper remain independent fallbacks.

The Canora adapter must use the model's actual license and voice metadata and must not claim emotion control that the model does not expose. VoiceStyle is a backend-neutral hint; adapters may report that a style is unsupported rather than silently pretending to apply it.

## Configuration

The voice.* keys in config/default.ini define the preferred backend, voice, speed and enablement. Model paths and executable paths should be user-configurable and must not be downloaded or executed without explicit setup consent.

## Integration sequence

1. Implement and test Canora ONNX + Russian text/phoneme frontend.
2. Implemented: local Piper CLI fallback with model and metadata checks; Canora remains preferred unless profile selection requires Piper.
3. Implemented: optional Qt audio playback is connected to ChatController::assistantResponseReceived.
4. Implemented in source: the Qt playback controller can feed Canora audio through optional Russian MFA, convert IPA intervals into viseme events and stream long timelines in indexed 64-event packets to the Unreal face component. The component accumulates packets under one speech turn and one playback time origin. The text-timed approximation remains the fallback.
5. Implemented: the desktop settings page exposes Canora/Piper/Qwen3 engine preference, a persisted 0.5×–2.0× speech-speed control, voice test and stop controls. The assistant profile exposes speech enablement, Russian male/female selection and Calm/Neutral/Technical/Friendly style selection. Qwen3 applies these style instructions directly; Canora and Piper retain their model-defined voice character and do not guarantee expressive style changes. The speed control is passed to Canora/Piper as synthesis parameters; Qwen3 receives a natural-language pace hint, so its exact speaking rate is model-dependent. Qwen3 still requires the isolated runtime/model setup described below and `voice.qwen3.enabled = true`; the GUI does not silently download or enable a 4.5-GB model. Configure `voice.piper_executable`, `voice.piper_model` (female Russian voice) and `voice.piper_male_model` for a separate male Russian Piper voice. The male model setting is empty by default: install a compatible male ONNX model and matching `.json` metadata, then set its path. AutoMindAI does not assume that a model filename corresponds to a particular voice. Canora setup is described in [CANORA_SETUP_RU.md](CANORA_SETUP_RU.md).


## Offline Russian speech recognition (STT)

The desktop UI includes a push-to-talk microphone control. It records at most 30 seconds, normalizes input to mono 16 kHz PCM16 WAV, and sends the temporary recording to a resident local Faster-Whisper worker. Recognized Russian text is passed to the existing chat controller; the assistant response then uses the selected TTS backend. Audio is not uploaded to a cloud transcription service. Temporary WAV files are deleted after processing or cancellation.

Install explicitly from the repository root in PowerShell:

    .\\tools\\setup_whisper_stt.ps1

The setup creates a separate Python 3.12 environment and downloads the multilingual Faster-Whisper small model into models/whisper-small. Set voice.stt.python and voice.stt.model_dir to the absolute paths printed by the script if the application is installed outside the repository. Set voice.stt.device to cpu or cuda when automatic device selection is not appropriate. The model is not downloaded at application startup. The microphone requires Windows microphone permission and a supported input device. Recognition is push-to-talk, not continuous wake-word listening.

## Qwen3-TTS (optional)

The first Qwen backend uses the official Qwen3-TTS 1.7B VoiceDesign model. The official model card lists Russian among its supported languages and supports natural-language voice/style instructions. The model is published under Apache-2.0; retain the upstream license and notices when redistributing it. The model download is approximately 4.5 GB, excluding the Python/PyTorch runtime and caches.

Install from a new PowerShell window at the repository root:

    .\tools\setup_qwen3_tts.ps1 -ModelDirectory ".\models\qwen3-tts-1.7b-voicedesign"

The script creates a separate Python 3.12 environment, installs PyTorch and qwen-tts, and downloads the model only because the user explicitly started the setup script. It does not modify the Canora/Piper environment. GPU mode is selected automatically when PyTorch detects CUDA; set voice.qwen3.device = cpu to force CPU mode or cuda:0 to require CUDA. CPU inference for a 1.7B model can be slow and memory-intensive.

After setup, set these values in config/default.ini. Copy the exact absolute paths printed by the script for the Python interpreter and model directory. The Qt app resolves relative paths from its executable directory, which can differ from the repository root used by the setup script:

- voice.qwen3.enabled = true
- voice.qwen3.python = use the absolute Python path printed by the setup script
- voice.qwen3.worker = tools/qwen3_tts_worker.py
- voice.qwen3.model_dir = use the absolute model directory printed by the setup script
- voice.qwen3.device = auto
- voice.engine = qwen3

The Qwen worker loads the model once and keeps its Python process alive for subsequent requests. Model loading happens on the first synthesis request and can take several minutes; synthesis runs away from the GUI thread. If Qwen fails, VoiceManager can fall back to Canora/Piper. Male and female presentation are requested as voice-design instructions, not guaranteed fixed speaker identities; test the resulting voice before selecting it as the default. The adapter maps Neutral/Calm/Technical/Friendly and speed hints to natural-language instructions. When local Russian Montreal Forced Aligner (MFA) is configured through `AUTOMINDAI_MFA_EXECUTABLE`, `AUTOMINDAI_MFA_DICTIONARY` and `AUTOMINDAI_MFA_ACOUSTIC_MODEL`, the worker aligns the generated Qwen WAV against the original text and returns validated phone intervals to the C++ playback controller. Set the optional `AUTOMINDAI_MFA_ENV_ROOT` when MFA runs inside a dedicated Windows environment whose runtime DLL folders are not on PATH. MFA is optional: if it is absent, fails, or returns invalid intervals, the controller explicitly logs the reason and uses the existing approximate text-timed viseme fallback. Phone alignment is capped at 512 intervals and 30 seconds to match the Unreal companion protocol.

**Streaming status:** the current AutoMindAI worker calls `generate_voice_design()` and receives a complete waveform before writing a WAV file. This is non-streaming playback, even though the Qwen3-TTS model family advertises a streaming-capable architecture. In the upstream Python wrapper, `non_streaming_mode=False` is documented as simulating streaming text input; it does not by itself provide true incremental audio output. Do not enable that flag and label the result as audio streaming. A true low-latency path requires a supported incremental audio/code-token API, bounded PCM chunk framing, cancellation/back-pressure, and a playback consumer that starts before synthesis finishes.

The worker IPC contract rejects duplicate JSON keys, unknown fields, invalid UTF-8, oversized protocol lines, and output paths that are not existing absolute regular temporary files. The C++ process adapter bounds worker response lines and handles partial process writes with a timeout. These checks harden the existing request/response transport; they do not make synthesis itself streaming.

Qwen remains disabled by default. No model is downloaded at application startup, and the worker sets Hugging Face/Transformers offline mode after model setup.
