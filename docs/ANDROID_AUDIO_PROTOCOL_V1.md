# AutoMindAI Android Audio Protocol v1

Status: bounded PCM16LE assembler, Android capture primitive, binary client sender,
protocol tests, and a fail-closed authenticated WebSocket gateway core are implemented.
A production identity-provider adapter and Android UI/session wiring remain pending;
Faster-Whisper is not yet operational end-to-end on Android.

## Transport

Use the authenticated `wss://` Android endpoint. Do not expose
`src/companion/CompanionServer`: it is a separate loopback-only desktop/Unreal
companion channel. The external WebSocket backend must authenticate the client
and bind the `session_id` to that authenticated principal before dispatching
any audio control or binary frame.

Each audio request is one JSON control stream plus binary WebSocket frames:

1. `audio.start` JSON control frame.
2. Zero or more binary frames containing raw PCM16 little-endian samples.
3. `audio.end` JSON control frame, or `audio.cancel` JSON control frame.

## Start frame

```json
{"protocol":"automindai.audio","version":1,"type":"audio.start","session_id":"session-1","request_id":"req-1","encoding":"pcm_s16le","sample_rate_hz":16000,"channels":1}
```

Binary frames are contiguous chunks for the active `request_id`; the gateway
assigns zero-based sequence numbers in arrival order. The v1 assembler API takes
the request ID and sequence as authenticated gateway metadata alongside each
binary payload.

## End and cancel

```json
{"protocol":"automindai.audio","version":1,"type":"audio.end","session_id":"session-1","request_id":"req-1","last_sequence":4}
```

```json
{"protocol":"automindai.audio","version":1,"type":"audio.cancel","session_id":"session-1","request_id":"req-1"}
```

`audio.end.last_sequence` is the final zero-based sequence. Empty streams are
rejected. Cancel discards buffered audio and validates the active session and
request identifiers.

## Bounds and validation

- Mono, 16,000 Hz, signed PCM16 little-endian.
- Binary chunk: 1..262,144 bytes; even byte count required.
- Audio request: at most 30 seconds / 960,000 PCM bytes.
- JSON control frame: at most 8 KiB.
- Session and request IDs: 1..64 ASCII characters from letters, digits, `.`, `_`, `:`, `-`.
- Chunks must be strictly contiguous, starting at sequence zero.
- Duplicate JSON keys, unknown/missing control fields, boolean values in integer
  fields, invalid identifiers and mismatched cancel/end frames are rejected.
- The assembler emits a temporary PCM16 mono 16 kHz WAV, matching
  `tools/whisper_stt_worker.py` input validation.

## Android capture implementation

`AndroidPcmAudioRecorder` captures only after the caller explicitly starts it and
has obtained `RECORD_AUDIO`. It uses Android `AudioRecord` in foreground work,
produces 16 kHz mono PCM16LE chunks, enforces the 30-second/960,000-byte cap,
and releases the microphone on completion, cancellation, or error. It does not
write microphone audio to persistent storage. `ChatSocketClient.sendAudioChunk`
sends raw binary frames with a bounded OkHttp queue; the gateway assigns sequence
numbers in arrival order as specified above. The gateway core is implemented in
`tools/android_audio_gateway.py`; it rejects connections unless a real token verifier
and transcriber are injected. The capture primitive is still not wired to the UI because
the repository does not yet provide a verified Android session-token adapter.

## Pending integration

The remaining backend work is the production identity-provider verifier and the
conversation-orchestrator adapter. The gateway core already binds the authenticated
principal's server-issued `session_id`, assigns binary-frame sequence numbers,
uses `AudioSessionAssembler`, invokes the resident Faster-Whisper worker, and returns
a transcript event. It does not yet route that transcript into the conversation
orchestrator. Android `MainActivity` still uses the platform `SpeechRecognizer` and
must not expose this audio ingress until token refresh, capture lifecycle, control
frames, and transcript handling are wired and device-tested. TTS output framing and
Android `AudioTrack` playback remain a separate implementation stage.
