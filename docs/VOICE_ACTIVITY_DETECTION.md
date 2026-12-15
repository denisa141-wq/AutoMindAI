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

## Qt microphone integration

The desktop SpeechRecognitionController feeds microphone PCM frames into the VAD while retaining the complete original capture for transcription. Input is converted to mono signed PCM16 for VAD analysis using 10 ms frames; the saved WAV continues through the existing normalization path to mono 16 kHz PCM16. Once speech has been detected and the configured silence hangover expires, recording stops automatically and the captured utterance is sent to the resident Faster-Whisper worker. Manual stop remains available. A silent recording that never crosses the speech threshold is bounded by the existing 30-second recording limit.

Settings in `config/default.ini`:
- `voice.stt.vad.enabled`: enable automatic speech endpointing (default true).
- `voice.stt.vad.start_frames`: consecutive frames required to confirm speech (clamped to 1–10).
- `voice.stt.vad.end_silence_frames`: silence frames required to end an utterance (clamped to 5–100; 18 frames = 180 ms).
- `voice.stt.vad.minimum_speech_frames`: minimum active frames accepted by the detector (clamped to 1–100).

This integration uses energy-based VAD, not neural speech recognition. Validate thresholds with the target microphone and workshop noise before relying on automatic endpointing in a noisy garage.
