# Android Audio Gateway — deployment boundary

## Current implementation

`tools/android_audio_gateway.py` adds an authenticated WebSocket session handler and a resident Faster-Whisper worker client. It consumes the existing `automindai.audio` v1 protocol from `tools/audio_session_protocol.py`. The handler verifies the bearer credential before accepting the socket, validates the immutable account UUID and session claims returned by the verifier, and requires every client `session_id` to equal the authenticated session claim. The account ID is never accepted from an Android frame.

The gateway accepts JSON control frames and binary PCM16LE frames, assigns contiguous sequence numbers on the server, enforces the existing 30-second/960,000-byte protocol cap, limits concurrent connections, applies an active-recording and idle timeout, and removes the temporary WAV after transcription or on failure/disconnect. Audio and credentials are not logged. The Whisper worker is a single resident subprocess and serializes requests so responses cannot be mis-associated.

## Mandatory deployment configuration

The repository does not yet contain a production identity-provider adapter that verifies Android access tokens. `create_app()` therefore requires an injected `BearerTokenVerifier` and `Transcriber`; if either is absent, every audio connection is rejected before WebSocket acceptance. Do not replace this with a hard-coded token, client-supplied account ID, query-string token, or a development bypass.

The verifier must validate token signature, issuer, audience, expiry and revocation/session status against the configured identity provider, then return `AudioPrincipal(account_id=<immutable UUID>, session_id=<server-issued session id>, expires_at=<Unix seconds>)`. It must not merely decode JWT claims without cryptographic verification. The gateway revalidates the token and compares account/session identity after transcription before returning a transcript, so a revoked or expired session cannot receive the result. The Android app must obtain this short-lived credential through the existing account login flow once that flow exposes a supported token contract.

Run only behind a TLS-terminating reverse proxy and expose `wss://` to Android. Configure the ASGI server's WebSocket maximum frame size to 262,144 bytes and connection limits at the proxy. For Uvicorn, the deployment wrapper should use `--ws-max-size 262144` and a conservative `--limit-concurrency` value; do not bind the service to a public interface unless the trusted TLS proxy is the only permitted ingress. Do not trust forwarded headers unless the proxy is explicitly trusted. Keep the service on a private network; never expose the desktop loopback `CompanionServer`.

The gateway environment installs `tools/android_audio_gateway_requirements.txt`, including Faster-Whisper. Provision the model before deployment and set `AUTOMINDAI_WHISPER_MODEL` to its local directory; the worker runs offline and does not download model files. If the gateway and model dependencies use separate virtual environments, point the worker command at the environment that has Faster-Whisper installed. Example app factory (after constructing the app with real injected dependencies):

```python
from tools.android_audio_gateway import WhisperWorkerClient, create_app
# Supply a real verifier implementation backed by the configured identity provider.
worker = WhisperWorkerClient([".venv-whisper/bin/python", "tools/whisper_stt_worker.py"])
app = create_app(verifier=identity_provider_verifier, transcriber=worker)
```

The module intentionally does not publish a module-level `app`: a runnable default would either need an unverified identity adapter or would create a misleading endpoint. A deployment wrapper must construct the app with real dependencies and run it behind TLS.

## Not yet end-to-end

This gateway returns a transcript event to the authenticated WebSocket client. It does not yet deliver that transcript into the existing conversation orchestrator, and Android `MainActivity` does not yet wire `AudioRecord` capture, bearer-token refresh, control-frame sequencing, and transcript handling to the chat UI. Those steps remain blocked on the identity-provider token contract and the app's account-session integration. Faster-Whisper must not be described as fully active on Android until those pieces and device-level tests pass.

## Validation

Run `python -m pytest -q tests/test_android_audio_gateway.py tests/test_audio_session_protocol.py tests/test_audio_whisper_integration.py`. The gateway tests use an injected fake verifier/transcriber and do not require a live model or credentials. They verify fail-closed authentication, authenticated session binding, transcript response and temporary WAV cleanup.
