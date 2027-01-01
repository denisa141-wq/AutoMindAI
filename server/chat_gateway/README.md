# AutoMindAI Chat Gateway

A small authenticated OpenAI Chat Completions-compatible proxy for the Android client. The Android app authenticates to this gateway with its own bearer token. The provider API key and provider model are held only in server environment variables.

## API

- `GET /health` — public process liveness only.
- `GET /v1/status` — authenticated configuration status without exposing secrets.
- `POST /v1/chat/completions` — authenticated non-streaming Chat Completions request and response.

The gateway accepts system, user and assistant text messages. It intentionally rejects tool messages, arbitrary extra fields and streaming until those features have an explicit contract. The configured upstream model overrides the client model name, and the server enforces its own output-token ceiling.

## Configuration

Copy `.env.example` to a protected environment file and configure:

- `AUTOMINDAI_CHAT_TOKEN`: independent random bearer token for Android.
- `AUTOMINDAI_CHAT_UPSTREAM_URL`: fixed provider OpenAI-compatible base URL, normally ending in `/v1`.
- `AUTOMINDAI_CHAT_UPSTREAM_KEY`: provider credential; never put it in Android settings or source control.
- `AUTOMINDAI_CHAT_UPSTREAM_MODEL`: exact model identifier accepted by the selected provider endpoint.

The upstream must use HTTPS. HTTP is accepted only for an explicitly enabled loopback development endpoint. Redirects are disabled so provider credentials cannot be forwarded to another host. Inbound JSON bodies are capped at 256 KiB; request/response size, token count and timeout are bounded. Upstream error bodies are not returned to clients.

## Run

```bash
python3 -m venv .venv
. .venv/bin/activate
pip install -r server/chat_gateway/requirements.txt
set -a; . server/chat_gateway/.env; set +a
uvicorn server.chat_gateway.app.main:app --host 127.0.0.1 --port 8767
```

Bind to loopback behind the TLS reverse proxy. The reverse proxy should enforce per-client request-rate limits as well as HTTPS. Do not expose the upstream provider key, this gateway's bearer token, or any database ports in public logs or repository files.

For container deployment, create `server/chat_gateway/.env` from `.env.example` and run from the repository root:

```bash
docker compose -f server/chat_gateway/docker-compose.yml up -d --build
```

The container runs as an unprivileged user, has a read-only root filesystem, drops Linux capabilities and publishes only to host loopback.

## Tests

Run from the repository root with `python server/run_tests.py`. Tests use an in-memory HTTPX mock transport; they do not call a real provider and do not prove provider credentials or model availability.
