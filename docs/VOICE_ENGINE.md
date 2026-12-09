# Voice subsystem

## Status

The branch contains the provider-neutral C++20 synthesis contract, the Canora ONNX worker and a Qt process adapter that returns validated PCM audio. When Qt Multimedia is installed, assistant responses can be played through the default audio device and the waveform amplitude drives bounded mouth movement. Piper, microphone capture and phoneme/viseme lip-sync remain subsequent steps.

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
4. The current optional Qt playback controller feeds measured waveform RMS amplitude to the avatar bridge. This is coarse mouth movement, not phoneme/viseme synchronization; do not describe it as accurate lip-sync.
5. Add GUI controls for voice, speed, test playback and mute.
