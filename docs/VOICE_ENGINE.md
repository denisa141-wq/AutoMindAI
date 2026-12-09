# Voice subsystem

## Status

This change introduces the provider-neutral C++20 synthesis contract and fallback manager. It does **not** yet generate or play sound. Canora/Kokoro ONNX inference, Piper process integration, audio playback, microphone capture and audio-driven avatar lip-sync remain subsequent implementation steps.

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
2. Implement Piper fallback and deterministic backend discovery.
3. Add a Qt audio playback controller and connect ChatController::assistantResponseReceived.
4. Feed measured audio amplitude/phoneme timings to the avatar bridge. Do not drive lip-sync from a guessed timer or from text length.
5. Add GUI controls for voice, speed, test playback and mute.
