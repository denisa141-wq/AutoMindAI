import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PROTOCOL = ROOT / "protocol" / "device_gateway" / "v1"


class DeviceGatewaySchemaTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.message = json.loads((PROTOCOL / "device-message.schema.json").read_text())
        cls.session = json.loads((PROTOCOL / "gateway-session.schema.json").read_text())
        cls.capabilities = json.loads((PROTOCOL / "capabilities.json").read_text())

    def test_protocol_version_and_required_envelope_fields(self):
        self.assertEqual(self.capabilities["protocol"], self.message["properties"]["protocol"]["const"])
        self.assertEqual(1, self.message["properties"]["protocol"]["const"])
        required = set(self.message["required"])
        self.assertTrue({"message_id", "idempotency_key", "source_device_id", "target_device_id",
                         "kind", "type", "created_at", "expires_at", "sequence", "capability",
                         "payload_encryption", "payload", "hop_count", "visited_devices"}.issubset(required))

    def test_every_message_type_has_one_capability_mapping(self):
        message_types = set(self.message["properties"]["type"]["enum"])
        mapping = self.capabilities["capabilities"]
        mapped_types = [item for values in mapping.values() for item in values]
        self.assertEqual(len(mapped_types), len(set(mapped_types)))
        self.assertEqual(message_types, set(mapped_types))

    def test_android_cpp_and_python_implement_the_same_allowlisted_types(self):
        sources = [
            (ROOT / "src" / "sync" / "device_gateway_protocol.cpp").read_text(),
            (ROOT / "android" / "app" / "src" / "main" / "java" / "com" / "automindai" / "DeviceFederationProtocol.kt").read_text(),
            (ROOT / "tools" / "device_gateway.py").read_text(),
        ]
        for message_type in self.message["properties"]["type"]["enum"]:
            for source in sources:
                self.assertIn(f'"{message_type}"', source, f"protocol type drift: {message_type}")

    def test_arbitrary_execution_and_vehicle_write_are_forbidden(self):
        message_types = set(self.message["properties"]["type"]["enum"])
        forbidden = set(self.capabilities["explicitly_forbidden"])
        self.assertTrue({"shell.exec", "file.read.arbitrary", "file.write.arbitrary",
                         "ecu.write", "ecu.flash", "code.execute"}.issubset(forbidden))
        self.assertTrue(message_types.isdisjoint(forbidden))

    def test_transport_encryption_is_truthfully_tls_only(self):
        self.assertEqual("transport-tls-v1", self.message["properties"]["payload_encryption"]["const"])

    def test_route_limits_are_bounded(self):
        self.assertEqual(4, self.message["properties"]["hop_count"]["maximum"])
        self.assertEqual(5, self.message["properties"]["visited_devices"]["maxItems"])
        cpp = (ROOT / "src" / "sync" / "device_gateway_protocol.hpp").read_text()
        kotlin_root = ROOT / "android" / "app" / "src" / "main" / "java" / "com" / "automindai"
        kotlin = (kotlin_root / "DeviceFederationProtocol.kt").read_text()
        android_client = (kotlin_root / "DeviceFederationClient.kt").read_text()
        python_gateway = (ROOT / "tools" / "device_gateway.py").read_text()
        self.assertIn("kDeviceGatewayMaxPayloadBytes = 48U * 1024U", cpp)
        self.assertIn("MAX_PAYLOAD_BYTES = 48 * 1024", kotlin)
        self.assertIn("MAX_MESSAGE_BYTES = 64 * 1024", android_client)
        self.assertIn("MAX_PAYLOAD_BYTES = 48 * 1024", python_gateway)
        self.assertIn("MAX_MESSAGE_BYTES = 64 * 1024", python_gateway)

    def test_sequence_bounds_match_signed_64_bit_runtime_contract(self):
        maximum = (1 << 63) - 1
        self.assertEqual(1, self.message["properties"]["sequence"]["minimum"])
        self.assertEqual(maximum, self.message["properties"]["sequence"]["maximum"])
        for variant in self.session["oneOf"]:
            properties = variant.get("properties", {})
            if "next_sequence" in properties:
                self.assertEqual(1, properties["next_sequence"]["minimum"])
                self.assertEqual(maximum, properties["next_sequence"]["maximum"])

    def test_session_contract_has_ready_message_and_protocol_version(self):
        ready = next(item for item in self.session["oneOf"]
                     if item["properties"]["type"]["const"] == "gateway.session.ready")
        self.assertEqual(1, ready["properties"]["protocol"]["const"])
        self.assertIn("device_id", ready["required"])
        self.assertIn("next_sequence", ready["required"])
        ack = next(item for item in self.session["oneOf"]
                   if item["properties"]["type"]["const"] == "gateway.ack")
        self.assertIn("next_sequence", ack["required"])


if __name__ == "__main__":
    unittest.main()
