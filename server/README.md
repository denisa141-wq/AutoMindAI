# AutoMindAI Backend

This directory contains the Python HTTP gateways used by the Android client and the shared backend test runner.

| Service | Path | Default local port | Purpose |
|---|---|---:|---|
| Speech Gateway | `speech_gateway/` | 8765 | Authenticated Faster-Whisper transcription and Qwen3-TTS WAV synthesis |
| Memory Gateway | `memory_gateway/` | 8766 | Authenticated note sync, semantic search, PostgreSQL persistence and Qdrant outbox |
| Chat Gateway | `chat_gateway/` | 8767 | Authenticated OpenAI-compatible chat proxy; provider credentials remain server-side |

All services expose `/health` for liveness. Speech model status is available at authenticated `GET /v1/status`. Memory exposes model configuration at `/ready` and authenticated outbox diagnostics at `GET /v1/ops/outbox`. Chat exposes authenticated configuration status at `GET /v1/status` and `POST /v1/chat/completions`.

## Tests

Run all service suites from the repository root:

```bash
python server/run_tests.py
```

The runner executes each gateway's `tests/` directory in a separate pytest process because the applications use the package name `app`.

The GitHub Actions workflow `.github/workflows/server-gateway-tests.yml` installs only the lightweight dependencies required by mocked contract tests, validates `FILE_MANIFEST.txt`, runs all three suites, and compiles the Python sources. It does not download model weights or require PostgreSQL, Qdrant, CUDA, or a physical Android device.

## Chat integration

The Chat Gateway uses a fixed, server-configured HTTPS upstream and an independent Android bearer token. The provider key never leaves the server. Streaming and tool calls are intentionally not supported by this first contract. See `chat_gateway/README.md`.

To connect the Android client's cloud/failover slot, configure its cloud base URL to the Chat Gateway's public HTTPS base URL ending in `/v1`, set its cloud API-key field to the gateway token, and set a non-empty model label. The gateway replaces the client model label with `AUTOMINDAI_CHAT_UPSTREAM_MODEL` before forwarding. The provider's actual API key belongs only in the server environment.

## Runtime and deployment boundary

A passing unit suite verifies API contracts and mocked engine/storage behavior only. It does not establish that the gateways are deployed or reachable, that PostgreSQL/Qdrant are healthy, that Faster-Whisper/Qwen3-TTS weights are present, that the upstream provider credentials work, or that speech inference works on target hardware.

Deploy only to a confirmed production runtime. Keep gateway ports bound to loopback behind an authenticated TLS reverse proxy; never expose PostgreSQL or Qdrant publicly. Configure separate high-entropy bearer tokens and persistent model/database volumes. Do not copy production secrets into this repository or development notebooks.
