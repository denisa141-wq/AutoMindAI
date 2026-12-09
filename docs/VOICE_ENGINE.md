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
3. Optional Qwen3-TTS or cloud TTS as a separately configured expressive backend. It must not be required for offline operation.

The Canora adapter must use the model's actual license and voice metadata and must not claim emotion control that the model does not expose. VoiceStyle is a backend-neutral hint; adapters may report that a style is unsupported rather than silently pretending to apply it.

## Configuration

The voice.* keys in config/default.ini define the preferred backend, voice, speed and enablement. Model paths and executable paths should be user-configurable and must not be downloaded or executed without explicit setup consent.

## Integration sequence

1. Implement and test Canora ONNX + Russian text/phoneme frontend.
2. Implemented: local Piper CLI fallback with model and metadata checks; Canora remains preferred unless profile selection requires Piper.
3. Implemented: optional Qt audio playback is connected to ChatController::assistantResponseReceived.
4. Implemented in source: the Qt playback controller can feed Canora audio through optional Russian MFA, convert IPA intervals into viseme events and stream long timelines in indexed 64-event packets to the Unreal face component. The component accumulates packets under one speech turn and one playback time origin. The text-timed approximation remains the fallback.
5. GUI voice settings and test/mute controls still need completion. Configure `voice.piper_executable`, `voice.piper_model` (female Russian voice) and `voice.piper_male_model` for a separate male Russian Piper voice. The male model setting is empty by default: install a compatible male ONNX model and matching `.json` metadata, then set its path. AutoMindAI does not assume that a model filename corresponds to a particular voice. Canora setup is described in [CANORA_SETUP_RU.md](CANORA_SETUP_RU.md).
