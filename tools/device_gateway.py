#!/usr/bin/env python3
"""Fail-closed WebSocket relay for federated AutoMindAI device installations.

The gateway has no built-in credentials. A deployment must inject an identity
provider that validates server-issued pairing tokens and authorizes each target.
The gateway routes only typed, allowlisted messages; it never exposes shell,
filesystem, arbitrary code execution, or ECU write operations.
"""
from __future__ import annotations

import asyncio
from contextlib import asynccontextmanager
import importlib
import json
import os
import re
import sys
import time
import uuid
from collections import OrderedDict, deque
from dataclasses import dataclass
from typing import Protocol

if __package__:
    from .device_gateway_state import MAX_SEQUENCE, SQLiteDeviceGatewayStateStore
else:  # Running the gateway as a standalone tools/device_gateway.py module.
    from device_gateway_state import MAX_SEQUENCE, SQLiteDeviceGatewayStateStore

PROTOCOL_VERSION = 1
MAX_MESSAGE_BYTES = 64 * 1024
MAX_PAYLOAD_BYTES = 48 * 1024
MAX_TTL_SECONDS = 24 * 60 * 60
MAX_HOPS = 4
MAX_DEDUP_ENTRIES = 65_536
TOKEN_RE = re.compile(r"[A-Za-z0-9._~+/-]{20,8188}={0,4}\Z", re.ASCII)
DEVICE_RE = re.compile(r"[A-Za-z0-9._-]{1,128}\Z", re.ASCII)
SESSION_RE = re.compile(r"[A-Za-z0-9._:-]{1,128}\Z", re.ASCII)
UUID_RE = re.compile(
    r"[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[1-8][0-9a-fA-F]{3}-[89abAB][0-9a-fA-F]{3}-[0-9a-fA-F]{12}\Z",
    re.ASCII,
)
TYPE_CAPABILITY_KIND = {
    "chat.message": ("chat.exchange", "event"),
    "device.heartbeat": ("device.presence", "event"),
    "device.capabilities": ("device.presence", "event"),
    "service.health": ("device.presence", "event"),
    "memory.note.upsert": ("memory.write", "event"),
    "memory.note.tombstone": ("memory.write", "event"),
    "memory.query": ("memory.read", "request"),
    "avatar.state": ("avatar.present", "event"),
    "speech.started": ("avatar.present", "event"),
    "speech.ended": ("avatar.present", "event"),
    "model.infer.request": ("model.infer", "request"),
    "model.infer.response": ("model.infer", "response"),
    "message.ack": ("device.presence", "ack"),
    "agent.status": ("agent.collaboration", "event"),
    "agent.capabilities": ("agent.collaboration", "event"),
    "agent.knowledge.proposal": ("agent.collaboration", "event"),
    "agent.validation.result": ("agent.collaboration", "event"),
    "trading.market.snapshot": ("trading.paper", "event"),
    "trading.signal": ("trading.paper", "event"),
    "trading.risk.decision": ("trading.paper", "event"),
    "trading.paper.fill": ("trading.paper", "event"),
}


@dataclass(frozen=True)
class DevicePrincipal:
    account_id: str
    device_id: str
    expires_at: float
    capabilities: frozenset[str]
    trusted: bool
    target_devices: frozenset[str] = frozenset()

    def active(self, now: float | None = None) -> bool:
        return self.expires_at > (time.time() if now is None else now)


class DeviceTokenVerifier(Protocol):
    async def verify(self, token: str) -> DevicePrincipal | None: ...

    async def authorize_target(
        self, principal: DevicePrincipal, target_device_id: str, capability: str
    ) -> bool: ...


class ConnectionLimiter:
    def __init__(self, limit: int = 32):
        if not 1 <= limit <= 256:
            raise ValueError("connection limit must be in [1, 256]")
        self._limit = limit
        self._active = 0
        self._lock = asyncio.Lock()

    async def try_acquire(self) -> bool:
        async with self._lock:
            if self._active >= self._limit:
                return False
            self._active += 1
            return True

    async def release(self) -> None:
        async with self._lock:
            if self._active <= 0:
                raise RuntimeError("connection limiter released without acquisition")
            self._active -= 1


class DeviceGatewayHub:
    """Live peer registry with optional durable anti-replay state."""

    def __init__(self, node_id: str, state_db_path: str | None = None):
        if not DEVICE_RE.fullmatch(node_id):
            raise ValueError("invalid gateway node id")
        self.node_id = node_id
        self._peers: dict[str, tuple[DevicePrincipal, object, str]] = {}
        self._last_sequence: dict[str, int] = {}
        self._idempotency: OrderedDict[str, tuple[str, int]] = OrderedDict()
        self._message_times: dict[str, deque[float]] = {}
        self._state_store = (
            SQLiteDeviceGatewayStateStore(state_db_path) if state_db_path else None
        )
        self._lock = asyncio.Lock()

    async def aclose(self) -> None:
        async with self._lock:
            if self._state_store is not None:
                await asyncio.to_thread(self._state_store.close)

    async def register(self, principal: DevicePrincipal, websocket: object, session_id: str) -> bool:
        async with self._lock:
            if principal.device_id in self._peers:
                return False
            self._peers[principal.device_id] = (principal, websocket, session_id)
            return True

    async def unregister(self, device_id: str, websocket: object) -> None:
        async with self._lock:
            current = self._peers.get(device_id)
            if current is not None and current[1] is websocket:
                self._peers.pop(device_id, None)

    async def next_sequence(self, device_id: str) -> int:
        async with self._lock:
            if self._state_store is not None:
                return await asyncio.to_thread(self._state_store.next_sequence, device_id)
            return min(self._last_sequence.get(device_id, 0) + 1, MAX_SEQUENCE)

    async def reserve_message(
        self,
        device_id: str,
        sequence: int,
        idempotency_key: str,
        expires_at_unix: int | None = None,
        now_unix: int | None = None,
    ) -> str:
        if isinstance(sequence, bool) or not isinstance(sequence, int) or not 0 < sequence <= MAX_SEQUENCE:
            return "invalid_sequence"
        async with self._lock:
            if self._state_store is not None:
                return await asyncio.to_thread(
                    self._state_store.reserve_message,
                    device_id,
                    sequence,
                    idempotency_key,
                    expires_at_unix=expires_at_unix,
                    now_unix=now_unix,
                )
            existing_idempotency = self._idempotency.get(idempotency_key)
            if existing_idempotency is not None:
                return "duplicate" if existing_idempotency == (device_id, sequence) else "idempotency_conflict"
            expected = self._last_sequence.get(device_id, 0) + 1
            if sequence < expected:
                return "replay"
            if sequence > expected:
                return "sequence_gap"
            now = time.monotonic()
            times = self._message_times.setdefault(device_id, deque())
            while times and now - times[0] >= 60.0:
                times.popleft()
            if len(times) >= 120:
                return "rate_limited"
            times.append(now)
            self._last_sequence[device_id] = sequence
            self._idempotency[idempotency_key] = (device_id, sequence)
            while len(self._idempotency) > MAX_DEDUP_ENTRIES:
                self._idempotency.popitem(last=False)
            return "new"

    async def deliver(self, sender: DevicePrincipal, target_device_id: str,
                      envelope: dict) -> str:
        async with self._lock:
            target = self._peers.get(target_device_id)
        if target is None:
            return "offline"
        target_principal, websocket, session_id = target
        if (not target_principal.trusted or target_principal.account_id != sender.account_id or
                not target_principal.active()):
            return "denied"
        forwarded = dict(envelope)
        forwarded["hop_count"] = int(envelope["hop_count"]) + 1
        forwarded["visited_devices"] = list(envelope["visited_devices"]) + [self.node_id]
        if forwarded["hop_count"] > MAX_HOPS or self.node_id in envelope["visited_devices"]:
            return "route_loop"
        try:
            await websocket.send_json({
                "type": "gateway.message",
                "protocol": PROTOCOL_VERSION,
                "session_id": session_id,
                "message": forwarded,
            })
        except Exception:
            await self.unregister(target_device_id, websocket)
            return "offline"
        return "delivered"


def _bearer(headers) -> str | None:
    raw = headers.get("authorization", "")
    if not isinstance(raw, str) or not raw.startswith("Bearer "):
        return None
    token = raw[7:]
    return token if TOKEN_RE.fullmatch(token) else None


def validate_envelope(envelope: object, principal: DevicePrincipal,
                      now_unix: int | None = None) -> tuple[dict | None, str | None]:
    if not isinstance(envelope, dict):
        return None, "message must be an object"
    if envelope.get("protocol") != PROTOCOL_VERSION:
        return None, "unsupported protocol version"
    message_id = envelope.get("message_id")
    idempotency_key = envelope.get("idempotency_key")
    source = envelope.get("source_device_id")
    target = envelope.get("target_device_id")
    if (not isinstance(message_id, str) or not UUID_RE.fullmatch(message_id) or
            not isinstance(idempotency_key, str) or not UUID_RE.fullmatch(idempotency_key) or
            not isinstance(source, str) or not DEVICE_RE.fullmatch(source) or
            not isinstance(target, str) or not DEVICE_RE.fullmatch(target) or
            source != principal.device_id or target == source):
        return None, "invalid message or device identity"
    kind = envelope.get("kind")
    message_type = envelope.get("type")
    capability = envelope.get("capability")
    if not isinstance(message_type, str) or TYPE_CAPABILITY_KIND.get(message_type) != (capability, kind):
        return None, "message type, kind or capability is not allowlisted"
    created = envelope.get("created_at")
    expires = envelope.get("expires_at")
    sequence = envelope.get("sequence")
    now = int(time.time()) if now_unix is None else now_unix
    if (isinstance(created, bool) or not isinstance(created, int) or
            isinstance(expires, bool) or not isinstance(expires, int) or
            created <= 0 or expires <= created or created > now + 300 or
            expires <= now or expires - created > MAX_TTL_SECONDS):
        return None, "message is expired or has an invalid time window"
    if isinstance(sequence, bool) or not isinstance(sequence, int) or not 0 < sequence <= MAX_SEQUENCE:
        return None, "invalid message sequence; expected a positive signed 64-bit integer"
    if not isinstance(envelope.get("payload_encryption"), str) or envelope["payload_encryption"] != "transport-tls-v1":
        return None, "only the configured TLS transport is currently supported"
    payload = envelope.get("payload")
    if not isinstance(payload, dict):
        return None, "payload must be a JSON object"
    try:
        payload_bytes = json.dumps(payload, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    except (TypeError, ValueError):
        return None, "payload is not JSON serializable"
    if not payload_bytes or len(payload_bytes) > MAX_PAYLOAD_BYTES:
        return None, "payload exceeds 48 KiB"
    hops = envelope.get("hop_count")
    visited = envelope.get("visited_devices")
    if (isinstance(hops, bool) or not isinstance(hops, int) or not 0 <= hops <= MAX_HOPS or
            not isinstance(visited, list) or not 1 <= len(visited) <= MAX_HOPS + 1 or
            any(not isinstance(item, str) or not DEVICE_RE.fullmatch(item) for item in visited) or
            len(set(visited)) != len(visited) or visited[0] != source or
            target in visited or hops != len(visited) - 1):
        return None, "invalid or cyclic message route"
    if capability not in principal.capabilities:
        return None, "device is not granted the requested capability"
    return envelope, None


async def _verify_current(verifier: DeviceTokenVerifier, token: str,
                          original: DevicePrincipal) -> bool:
    try:
        current = await asyncio.wait_for(verifier.verify(token), timeout=5.0)
    except Exception:
        return False
    return (isinstance(current, DevicePrincipal) and current.active() and current.trusted and
            current.device_id == original.device_id and current.account_id == original.account_id and
            current.capabilities == original.capabilities and
            current.target_devices == original.target_devices)


async def handle_device_socket(
    websocket,
    verifier: DeviceTokenVerifier | None,
    hub: DeviceGatewayHub | None,
    limiter: ConnectionLimiter,
    allowed_origins: frozenset[str] = frozenset(),
) -> None:
    origin = websocket.headers.get("origin")
    if origin is not None and origin not in allowed_origins:
        await websocket.close(code=1008, reason="websocket origin is not allowed")
        return
    token = _bearer(websocket.headers)
    device_header = websocket.headers.get("x-automindai-device", "")
    scheme = websocket.scope.get("scheme", "")
    if (verifier is None or hub is None or token is None or
            scheme not in {"wss", "https"} or not DEVICE_RE.fullmatch(device_header)):
        await websocket.close(code=1008, reason="secure transport, pairing or gateway unavailable")
        return
    try:
        principal = await asyncio.wait_for(verifier.verify(token), timeout=5.0)
    except Exception:
        principal = None
    if (not isinstance(principal, DevicePrincipal) or not principal.active() or
            not principal.trusted or principal.device_id != device_header or
            not DEVICE_RE.fullmatch(principal.account_id)):
        await websocket.close(code=1008, reason="device authentication failed")
        return
    if not await limiter.try_acquire():
        await websocket.close(code=1013, reason="device gateway capacity reached")
        return
    session_id = str(uuid.uuid4())
    registered = False
    try:
        await websocket.accept()
        registered = await hub.register(principal, websocket, session_id)
        if not registered:
            await websocket.close(code=4001, reason="device already connected")
            return
        await websocket.send_json({
            "type": "gateway.session.ready",
            "protocol": PROTOCOL_VERSION,
            "session_id": session_id,
            "device_id": principal.device_id,
            "gateway_node_id": hub.node_id,
            "next_sequence": await hub.next_sequence(principal.device_id),
        })
        while True:
            try:
                incoming = await asyncio.wait_for(websocket.receive(), timeout=120.0)
            except asyncio.TimeoutError:
                await websocket.close(code=1001, reason="device gateway idle timeout")
                break
            if incoming.get("type") == "websocket.disconnect":
                break
            raw = incoming.get("text")
            if not isinstance(raw, str):
                await websocket.close(code=1003, reason="text JSON messages only")
                break
            raw_bytes = raw.encode("utf-8")
            if len(raw_bytes) > MAX_MESSAGE_BYTES:
                await websocket.close(code=1009, reason="message exceeds 64 KiB")
                break
            try:
                wrapper = json.loads(raw)
            except (UnicodeDecodeError, json.JSONDecodeError):
                await websocket.close(code=1008, reason="invalid JSON")
                break
            if (not isinstance(wrapper, dict) or wrapper.get("type") != "gateway.message" or
                    wrapper.get("protocol") != PROTOCOL_VERSION or
                    wrapper.get("session_id") != session_id):
                await websocket.close(code=1008, reason="invalid gateway message envelope")
                break
            if not await _verify_current(verifier, token, principal):
                await websocket.close(code=1008, reason="device pairing expired or revoked")
                break
            envelope, error = validate_envelope(wrapper.get("message"), principal)
            if error or envelope is None:
                await websocket.close(code=1008, reason=error or "invalid message")
                break
            try:
                authorized = await asyncio.wait_for(
                    verifier.authorize_target(principal, envelope["target_device_id"], envelope["capability"]),
                    timeout=5.0,
                )
            except Exception:
                authorized = False
            if not authorized:
                await websocket.send_json({"type": "gateway.error", "protocol": PROTOCOL_VERSION,
                                           "session_id": session_id, "message": "target or capability is not authorized"})
                continue
            reservation = await hub.reserve_message(
                principal.device_id,
                envelope["sequence"],
                envelope["idempotency_key"],
                envelope["expires_at"],
            )
            if reservation == "duplicate":
                status = "duplicate"
            elif reservation == "rate_limited":
                await websocket.send_json({"type": "gateway.error", "protocol": PROTOCOL_VERSION,
                                           "session_id": session_id, "message": "device message rate limit reached"})
                continue
            elif reservation != "new":
                await websocket.close(code=1008, reason="replayed or non-contiguous device sequence")
                break
            else:
                status = await hub.deliver(principal, envelope["target_device_id"], envelope)
            if status == "route_loop":
                await websocket.close(code=1008, reason="gateway route loop or hop limit")
                break
            await websocket.send_json({
                "type": "gateway.ack",
                "protocol": PROTOCOL_VERSION,
                "session_id": session_id,
                "message_id": envelope["message_id"],
                "status": status,
                "next_sequence": await hub.next_sequence(principal.device_id),
            })
    finally:
        if registered:
            await hub.unregister(principal.device_id, websocket)
        await limiter.release()


def create_app(
    verifier: DeviceTokenVerifier | None,
    node_id: str = "gateway-server",
    max_connections: int = 32,
    state_db_path: str | None = None,
):
    try:
        from fastapi import FastAPI, WebSocket
    except ImportError as exc:
        raise RuntimeError("Install tools/device_gateway_requirements.txt") from exc
    if state_db_path is None:
        state_db_path = os.environ.get("AUTOMINDAI_DEVICE_GATEWAY_STATE_DB", "").strip() or None
    if getattr(verifier, "requires_durable_state", False) and not state_db_path:
        raise RuntimeError("Production Device Gateway identity requires AUTOMINDAI_DEVICE_GATEWAY_STATE_DB")
    hub = DeviceGatewayHub(node_id, state_db_path=state_db_path)
    allowed_origins = frozenset(
        item.strip()
        for item in os.environ.get("AUTOMINDAI_DEVICE_GATEWAY_ALLOWED_ORIGINS", "").split(",")
        if item.strip()
    )
    @asynccontextmanager
    async def lifespan(app):
        advertiser = None
        app.state.device_gateway_advertiser = None
        try:
            enabled = os.environ.get("AUTOMINDAI_DEVICE_GATEWAY_MDNS_ENABLED", "").strip().lower()
            if enabled == "true":
                bind_host = os.environ.get("AUTOMINDAI_DEVICE_GATEWAY_HOST", "127.0.0.1")
                bind_port = int(os.environ.get("AUTOMINDAI_DEVICE_GATEWAY_PORT", "8766"))
                certificate = os.environ.get("AUTOMINDAI_DEVICE_GATEWAY_TLS_CERT", "")
                private_key = os.environ.get("AUTOMINDAI_DEVICE_GATEWAY_TLS_KEY", "")
                if verifier is None or not callable(getattr(verifier, "verify", None)) or not callable(
                    getattr(verifier, "authorize_target", None)
                ):
                    raise RuntimeError("mDNS requires an active DeviceTokenVerifier")
                if (
                    not certificate or not private_key
                    or not os.path.isfile(certificate) or not os.path.isfile(private_key)
                ):
                    raise RuntimeError("mDNS requires the active TLS certificate and private key files")
                from device_gateway_discovery import DeviceGatewayAdvertiser
                advertiser = DeviceGatewayAdvertiser.from_environment(
                    node_id=node_id,
                    bind_host=bind_host,
                    port=bind_port,
                    certificate_path=certificate,
                )
                advertiser.start()
                app.state.device_gateway_advertiser = advertiser
            yield
        finally:
            if advertiser is not None:
                advertiser.close()
            app.state.device_gateway_advertiser = None
            try:
                await hub.aclose()
            finally:
                close_verifier = getattr(verifier, "aclose", None)
                if callable(close_verifier):
                    await close_verifier()

    app = FastAPI(
        title="AutoMindAI Device Gateway",
        docs_url=None,
        redoc_url=None,
        lifespan=lifespan,
    )
    limiter = ConnectionLimiter(max_connections)

    async def device_gateway(websocket):
        await handle_device_socket(websocket, verifier, hub, limiter, allowed_origins)

    device_gateway.__annotations__["websocket"] = WebSocket
    app.websocket("/v1/device-gateway/ws")(device_gateway)
    return app


def _load_verifier(spec: str) -> DeviceTokenVerifier:
    if ":" not in spec:
        raise RuntimeError("Verifier factory must be module:callable")
    module_name, factory_name = spec.split(":", 1)
    factory = getattr(importlib.import_module(module_name), factory_name)
    verifier = factory()
    if not hasattr(verifier, "verify") or not hasattr(verifier, "authorize_target"):
        raise RuntimeError("Verifier factory returned an invalid provider")
    return verifier


def main() -> None:
    spec = os.environ.get("AUTOMINDAI_DEVICE_TOKEN_VERIFIER_FACTORY", "")
    cert = os.environ.get("AUTOMINDAI_DEVICE_GATEWAY_TLS_CERT", "")
    key = os.environ.get("AUTOMINDAI_DEVICE_GATEWAY_TLS_KEY", "")
    state_db_path = os.environ.get("AUTOMINDAI_DEVICE_GATEWAY_STATE_DB", "").strip()
    if not spec or not cert or not key or not state_db_path:
        raise SystemExit(
            "Refusing startup: identity verifier, TLS certificate/key and persistent state database are required"
        )
    import uvicorn
    verifier = _load_verifier(spec)
    app = create_app(
        verifier,
        node_id=os.environ.get("AUTOMINDAI_DEVICE_GATEWAY_NODE_ID", "gateway-server"),
        max_connections=int(os.environ.get("AUTOMINDAI_DEVICE_GATEWAY_MAX_CONNECTIONS", "32")),
        state_db_path=state_db_path,
    )
    uvicorn.run(app,
                host=os.environ.get("AUTOMINDAI_DEVICE_GATEWAY_HOST", "127.0.0.1"),
                port=int(os.environ.get("AUTOMINDAI_DEVICE_GATEWAY_PORT", "8766")),
                ssl_certfile=cert, ssl_keyfile=key, proxy_headers=False,
                limit_concurrency=64, ws_max_size=MAX_MESSAGE_BYTES)


if __name__ == "__main__":
    # Keep the verifier's DevicePrincipal import identical to this script module.
    import sys
    sys.modules["device_gateway"] = sys.modules[__name__]
    main()
