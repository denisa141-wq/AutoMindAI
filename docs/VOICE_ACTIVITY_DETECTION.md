# Voice Activity Detection (VAD)

AutoMindAI's first VAD component is a deterministic, frame-based PCM16 energy detector.

## Contract
- Input: mono signed PCM16 samples in frames of a fixed duration, supplied by the caller.
- Output: `None`, `SpeechStarted`, or `SpeechEnded`.
- Start detection uses consecutive frames above an adaptive RMS threshold.
- End detection uses a lower threshold and configurable silence hangover.
- Noise adaptation runs only on frames that are not currently classified as speech.
- Adaptive start/end thresholds retain a strict hysteresis gap, including when background noise dominates the configured thresholds.
- Empty frames are ignored; invalid configuration is rejected.
- The detector does not open a microphone, resample audio, run a neural model, or implement wake-word detection.

## Integration boundary
The detector is intentionally independent of Qt and audio hardware. The Qt capture controller must convert each device-format chunk to mono PCM16 frames and feed them at a stable frame size before automatic endpointing is enabled. That device conversion and controller integration are a separate step; this component alone does not provide continuous listening or barge-in.

## Initial tuning
Defaults assume normalized RMS levels: speech start 0.018, speech end 0.010, three-frame start confirmation, and 18-frame silence hangover. Tune against recorded quiet speech, background noise, keyboard noise, and engine/workshop recordings before enabling automatic stop in production.
