# Server-side speech integration status

Implemented as source code in `server/speech_gateway`:
- Authenticated FastAPI endpoints matching the Android SpeechEngineGateway.
- Lazy Faster-Whisper adapter, CPU INT8 default, Russian transcription.
- Lazy official Qwen3-TTS Python adapter using the documented `generate_custom_voice` API.
- WAV validation, request-size limits, bearer-token checks, liveness/status endpoints.
- Unit tests that mock model inference and validate API/auth behavior.

Not yet performed:
- No deployment to the Ubuntu ARM64 server.
- No Python dependency installation or model download.
- No live Faster-Whisper or Qwen3-TTS inference.
- No TLS reverse proxy, certificate, or production secret installation.
- No Android-to-server end-to-end test.

Hardware gate:
The server previously inventoried as Ubuntu ARM64 has no confirmed NVIDIA CUDA GPU. The configured 1.7B Qwen3-TTS model is set to CUDA by default and will return an explicit 503 if unavailable; it must not be represented as operational on CPU. Faster-Whisper CPU INT8 is the practical initial ASR configuration. A separate GPU host or tested CPU fallback is required for 1.7B TTS.
