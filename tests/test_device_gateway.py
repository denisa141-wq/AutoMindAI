import asyncio
import json
import time
import unittest
import uuid
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import device_gateway as gateway  # noqa: E402


class FakeVerifier:
    def __init__(self, principals):
        self.principals = principals

    async def verify(self, token):
        return self.principals.get(token)

    async def authorize_target(self, principal, target_device_id, capability):
        target = next((p for p in self.principals.values() if p.device_id == target_device_id), None)
        return bool(target and target.trusted and target.account_id == principal.account_id and
                    capability in principal.capabilities and target.active())


class FakeWebSocket:
    def __init__(self, device_id, token, incoming=(), scheme="wss", origin=None):
        self.headers = {
            "authorization": f"Bearer {token}",
            "x-automindai-device": device_id,
        }
        if origin is not None:
            self.headers["origin"] = origin
        self.scope = {"scheme": scheme}
        self.incoming = list(incoming)
        self.sent = []
        self.accepted = False
        self.closed = None

    async def accept(self):
        self.accepted = True

    async def send_json(self, value):
        self.sent.append(value)

    async def close(self, code=1000, reason=""):
        self.closed = (code, reason)

    async def receive(self):
        if self.incoming:
            item = self.incoming.pop(0)
            if item.get("text") and self.sent and self.sent[0].get("type") == "gateway.session.ready":
                try:
                    wrapper = json.loads(item["text"])
                except json.JSONDecodeError:
                    wrapper = None
                if isinstance(wrapper, dict):
                    wrapper["session_id"] = self.sent[0]["session_id"]
                    item["text"] = json.dumps(wrapper)
            return item
        return {"type": "websocket.disconnect"}


def principal(device_id, capabilities=None, trusted=True, account="account-main"):
    return gateway.DevicePrincipal(
        account_id=account,
        device_id=device_id,
        expires_at=time.time() + 3600,
        capabilities=frozenset(capabilities or {"chat.exchange", "device.presence"}),
        trusted=trusted,
    )


def envelope(source="android-primary", target="desktop-pc", sequence=1, **overrides):
    value = {
        "protocol": 1,
        "message_id": str(uuid.uuid4()),
        "idempotency_key": str(uuid.uuid4()),
        "source_device_id": source,
        "target_device_id": target,
        "kind": "event",
        "type": "chat.message",
        "created_at": int(time.time()),
        "expires_at": int(time.time()) + 600,
        "sequence": sequence,
        "capability": "chat.exchange",
        "payload_encryption": "transport-tls-v1",
        "payload": {"text": "hello"},
        "hop_count": 0,
        "visited_devices": [source],
    }
    value.update(overrides)
    return value


class DeviceGatewayTests(unittest.TestCase):
    def test_server_frame_and_payload_limits_match_protocol_contract(self):
        self.assertEqual(64 * 1024, gateway.MAX_MESSAGE_BYTES)
        self.assertEqual(48 * 1024, gateway.MAX_PAYLOAD_BYTES)

    def test_valid_envelope_and_rejects_untyped_or_escalated_operations(self):
        source = principal("android-primary")
        valid, error = gateway.validate_envelope(envelope(), source)
        self.assertIsNotNone(valid)
        self.assertIsNone(error)
        for changed in (
            {"sequence": 1 << 63},
            {"type": "shell.exec", "capability": "chat.exchange"},
            {"type": "memory.query", "capability": "ecu.write", "kind": "request"},
            {"payload_encryption": "e2e-v1"},
            {"source_device_id": "other-device"},
            {"expires_at": int(time.time()) - 1},
            {"hop_count": 1},
            {"visited_devices": ["android-primary", "desktop-pc"]},
        ):
            invalid, reason = gateway.validate_envelope(envelope(**changed), source)
            self.assertIsNone(invalid)
            self.assertTrue(reason)

    def test_agent_collaboration_and_paper_trading_events_are_capability_scoped(self):
        cases = [
            ("agent.status", "agent.collaboration"),
            ("agent.capabilities", "agent.collaboration"),
            ("agent.knowledge.proposal", "agent.collaboration"),
            ("agent.validation.result", "agent.collaboration"),
            ("trading.market.snapshot", "trading.paper"),
            ("trading.signal", "trading.paper"),
            ("trading.risk.decision", "trading.paper"),
            ("trading.paper.fill", "trading.paper"),
        ]
        for message_type, capability in cases:
            source = principal("agent-source", capabilities={capability})
            value = envelope(
                source="agent-source",
                type=message_type,
                capability=capability,
                payload={"simulated": True} if capability == "trading.paper" else {"state": "ready"},
            )
            valid, error = gateway.validate_envelope(value, source)
            self.assertIsNotNone(valid, (message_type, error))
            wrong = dict(value, capability="device.presence")
            rejected, reason = gateway.validate_envelope(wrong, source)
            self.assertIsNone(rejected, message_type)
            self.assertTrue(reason)

    def test_rejects_oversized_payload_and_unknown_command(self):
        source = principal("android-primary")
        invalid, reason = gateway.validate_envelope(
            envelope(payload={"data": "x" * gateway.MAX_PAYLOAD_BYTES}), source
        )
        self.assertIsNone(invalid)
        self.assertIn("48 KiB", reason)
        invalid, reason = gateway.validate_envelope(envelope(type="ecu.flash", capability="device.presence"), source)
        self.assertIsNone(invalid)

    def test_hub_routes_to_live_peer_and_does_not_cross_accounts(self):
        async def run():
            hub = gateway.DeviceGatewayHub("gateway-node")
            sender = principal("android-primary")
            receiver = principal("desktop-pc")
            target_socket = FakeWebSocket("desktop-pc", "b" * 32)
            self.assertTrue(await hub.register(receiver, target_socket, "target-session"))
            self.assertEqual("delivered", await hub.deliver(sender, "desktop-pc", envelope()))
            forwarded = target_socket.sent[0]
            self.assertEqual("gateway.message", forwarded["type"])
            self.assertEqual("target-session", forwarded["session_id"])
            self.assertEqual(["android-primary", "gateway-node"], forwarded["message"]["visited_devices"])
            self.assertEqual(1, forwarded["message"]["hop_count"])
            other_account = principal("laptop-other", account="different-account")
            self.assertTrue(await hub.register(other_account, FakeWebSocket("laptop-other", "c" * 32), "other"))
            self.assertEqual("offline", await hub.deliver(sender, "unknown-device", envelope()))
            self.assertEqual("denied", await hub.deliver(sender, "laptop-other", envelope(target="laptop-other")))
        asyncio.run(run())

    def test_duplicate_and_replayed_sequences_are_distinguished(self):
        async def run():
            hub = gateway.DeviceGatewayHub("gateway-node")
            key = str(uuid.uuid4())
            self.assertEqual("new", await hub.reserve_message("android-primary", 1, key))
            self.assertEqual("duplicate", await hub.reserve_message("android-primary", 1, key))
            self.assertEqual("idempotency_conflict", await hub.reserve_message("android-primary", 2, key))
            self.assertEqual("replay", await hub.reserve_message("android-primary", 1, str(uuid.uuid4())))
            self.assertEqual("sequence_gap", await hub.reserve_message("android-primary", 3, str(uuid.uuid4())))
            self.assertEqual("invalid_sequence", await hub.reserve_message("android-primary", 1 << 63, str(uuid.uuid4())))
            self.assertEqual("new", await hub.reserve_message("android-primary", 2, str(uuid.uuid4())))
            self.assertEqual(3, await hub.next_sequence("android-primary"))
        asyncio.run(run())

    def test_signed_64_bit_maximum_sequence_is_accepted_once_in_memory(self):
        async def run():
            hub = gateway.DeviceGatewayHub("gateway-node")
            maximum = gateway.MAX_SEQUENCE
            hub._last_sequence["android-primary"] = maximum - 1
            self.assertEqual(maximum, await hub.next_sequence("android-primary"))
            self.assertEqual(
                "new",
                await hub.reserve_message("android-primary", maximum, str(uuid.uuid4())),
            )
            self.assertEqual(maximum, await hub.next_sequence("android-primary"))
            self.assertEqual(
                "replay",
                await hub.reserve_message("android-primary", maximum, str(uuid.uuid4())),
            )
        asyncio.run(run())

    def test_gateway_enforces_per_device_message_rate_limit(self):
        async def run():
            hub = gateway.DeviceGatewayHub("gateway-node")
            result = ""
            for sequence in range(1, 122):
                result = await hub.reserve_message("android-primary", sequence, str(uuid.uuid4()))
            self.assertEqual("rate_limited", result)
            self.assertEqual(121, await hub.next_sequence("android-primary"))
        asyncio.run(run())

    def test_connection_handler_authenticates_and_forwards_typed_message(self):
        async def run():
            sender = principal("android-primary")
            receiver = principal("desktop-pc")
            verifier = FakeVerifier({"a" * 32: sender, "b" * 32: receiver})
            hub = gateway.DeviceGatewayHub("gateway-node")
            target = FakeWebSocket("desktop-pc", "b" * 32)
            self.assertTrue(await hub.register(receiver, target, "desktop-session"))
            message = envelope()
            source = FakeWebSocket("android-primary", "a" * 32, [
                {"text": json.dumps({"type": "gateway.message", "protocol": 1,
                                     "session_id": "source-session", "message": message})},
                {"type": "websocket.disconnect"},
            ])
            await gateway.handle_device_socket(source, verifier, hub, gateway.ConnectionLimiter(4))
            self.assertTrue(source.accepted)
            self.assertEqual("gateway.session.ready", source.sent[0]["type"])
            self.assertEqual("gateway-node", source.sent[0]["gateway_node_id"])
            self.assertEqual("delivered", source.sent[-1]["status"])
            self.assertEqual(2, source.sent[-1]["next_sequence"])
            self.assertEqual("gateway.message", target.sent[0]["type"])
        asyncio.run(run())

    def test_websocket_frame_limit_reports_the_configured_64_kib_cap(self):
        async def run():
            sender = principal("android-primary")
            verifier = FakeVerifier({"a" * 32: sender})
            hub = gateway.DeviceGatewayHub("gateway-node")
            source = FakeWebSocket(
                "android-primary", "a" * 32,
                [{"text": "x" * (gateway.MAX_MESSAGE_BYTES + 1)}],
            )
            await gateway.handle_device_socket(
                source, verifier, hub, gateway.ConnectionLimiter(2)
            )
            self.assertEqual((1009, "message exceeds 64 KiB"), source.closed)
            await hub.aclose()
        asyncio.run(run())

    def test_rejects_unlisted_browser_origin_before_authentication(self):
        async def run():
            source = FakeWebSocket("android-primary", "a" * 32, origin="https://evil.example")
            hub = gateway.DeviceGatewayHub("gateway-node")
            verifier = FakeVerifier({"a" * 32: principal("android-primary")})
            await gateway.handle_device_socket(
                source, verifier, hub, gateway.ConnectionLimiter(4),
                frozenset({"https://trusted.example"})
            )
            self.assertEqual((1008, "websocket origin is not allowed"), source.closed)
            self.assertFalse(source.accepted)
            self.assertEqual([], source.sent)
        asyncio.run(run())

    def test_accepts_exact_allowlisted_browser_origin(self):
        async def run():
            source = FakeWebSocket("android-primary", "a" * 32, origin="https://trusted.example")
            hub = gateway.DeviceGatewayHub("gateway-node")
            verifier = FakeVerifier({"a" * 32: principal("android-primary")})
            await gateway.handle_device_socket(
                source, verifier, hub, gateway.ConnectionLimiter(4),
                frozenset({"https://trusted.example"})
            )
            self.assertTrue(source.accepted)
            self.assertEqual("gateway.session.ready", source.sent[0]["type"])
        asyncio.run(run())

    def test_idempotency_key_reuse_by_another_device_is_not_a_duplicate(self):
        async def run():
            hub = gateway.DeviceGatewayHub("gateway-node")
            key = "a" * 36
            self.assertEqual("new", await hub.reserve_message("android-primary", 1, key))
            self.assertEqual("duplicate", await hub.reserve_message("android-primary", 1, key))
            self.assertEqual("idempotency_conflict", await hub.reserve_message("desktop-pc", 1, key))
            await hub.aclose()
        asyncio.run(run())

    def test_connection_handler_fails_closed_without_tls_or_pairing(self):
        async def run():
            source = principal("android-primary")
            verifier = FakeVerifier({"a" * 32: source})
            insecure = FakeWebSocket("android-primary", "a" * 32, scheme="ws")
            await gateway.handle_device_socket(insecure, verifier, gateway.DeviceGatewayHub("gateway-node"),
                                               gateway.ConnectionLimiter(2))
            self.assertIsNotNone(insecure.closed)
            self.assertFalse(insecure.accepted)
            unpaired = FakeWebSocket("unknown-device", "a" * 32)
            await gateway.handle_device_socket(unpaired, verifier, gateway.DeviceGatewayHub("gateway-node"),
                                               gateway.ConnectionLimiter(2))
            self.assertIsNotNone(unpaired.closed)
            self.assertFalse(unpaired.accepted)
        asyncio.run(run())


if __name__ == "__main__":
    unittest.main()

