# AutoMindAI speech-engine integration contract

## Android client added
`com.automindai.speech.SpeechEngineGateway` is an HTTPS-only client for a trusted
AutoMindAI LAN/server gateway. It provides:
- `transcribePcm16`: wraps mono PCM16LE/16 kHz microphone data into WAV and
  calls `POST /v1/audio/transcriptions` as multipart (`file`, `language=ru`,
  `task=transcribe`).
- `synthesize`: calls `POST /v1/audio/speech` with JSON
  `{text, speaker, language, stream:false}` and accepts WAV/MP3/OGG bytes.
- Bounded payload sizes, endpoint validation, bearer authentication and no
  persistent audio storage.

## Required server API
The gateway must authenticate every request and expose:
- `POST /v1/audio/transcriptions` -> `{"text":"..."}`
  Backend implementation: Faster-Whisper, language `ru`, task `transcribe`.
- `POST /v1/audio/speech` -> binary audio with `Content-Type: audio/wav`
  Backend implementation: Qwen3-TTS 1.7B, selected speaker and language.

The server must bind only to a private interface or use a properly configured
TLS reverse proxy. Do not disable certificate validation. Store bearer tokens
in Android Keystore-backed settings; never hardcode credentials.

## Runtime facts / limitations
- This Android source archive does not contain Faster-Whisper/CTranslate2 model
  binaries or Qwen3-TTS model weights. The client does not make those engines
  magically available on the phone.
- Qwen3-TTS 1.7B should be hosted on a suitably provisioned local GPU server.
  A LAN deployment can work without internet once all model weights and
  dependencies are installed.
- Faster-Whisper is likewise a server-side Python/CTranslate2 service here;
  a phone-only offline STT engine would require a separate mobile-compatible
  runtime/model, which is not the same implementation.
- Existing Android `VoiceOutput` remains the on-device TTS fallback.
- Existing llama.cpp JNI is present, but CMake currently fetches llama.cpp at
  configure time. Fully offline builds require vendoring/pinning its source
  and building native ABIs; this archive does not include that dependency.

## Integration status
The Android speech gateway client and unit tests are added. It is not marked
connected to a live server until the server API, TLS certificate, token, model
weights, and device-to-server inference test are completed.
