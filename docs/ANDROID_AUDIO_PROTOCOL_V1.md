# AutoMindAI Android Audio Protocol v1

Status: bounded PCM16LE assembler and protocol contract tests implemented. The
network gateway integration is a separate pending task.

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

## Pending integration

The backend must bind the authenticated WebSocket session to `session_id`, map
binary frames to the active request and contiguous sequence, invoke
`AudioSessionAssembler`, pass the resulting WAV path to the resident
Faster-Whisper worker, and route recognized text to the orchestrator. TTS output
framing and Android `AudioTrack` playback are not specified by this v1 ingress
contract and remain a separate implementation stage.
