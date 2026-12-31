import hashlib
import ssl
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
import sys
sys.path.insert(0, str(ROOT / "tools"))

from device_gateway_discovery import (
    CAPABILITIES,
    ENDPOINT_PATH,
    SERVICE_TYPE,
    DeviceGatewayAdvertiser,
    DiscoveryConfigurationError,
    GatewayServiceRecord,
    certificate_sha256,
    parse_advertised_addresses,
)


TEST_CERTIFICATE = (
    "-----BEGIN CERTIFICATE-----\n"
    "YWJjZA==\n"
    "-----END CERTIFICATE-----\n"
)


class FakeServiceInfo:
    def __init__(self, **kwargs):
        self.kwargs = kwargs


class FakeZeroconf:
    instances = []

    def __init__(self, **kwargs):
        self.kwargs = kwargs
        self.registered = []
        self.unregistered = []
        self.closed = False
        self.instances.append(self)

    def register_service(self, info):
        self.registered.append(info)

    def unregister_service(self, info):
        self.unregistered.append(info)

    def close(self):
        self.closed = True


class DeviceGatewayDiscoveryTests(unittest.TestCase):
    def setUp(self):
        FakeZeroconf.instances.clear()

    def make_record(self):
        return GatewayServiceRecord(
            device_id="automindai-core-01",
            addresses=("192.168.10.20",),
            port=8766,
            tls_sha256="a" * 64,
        )

    def test_only_private_non_loopback_ipv4_addresses_are_advertised(self):
        self.assertEqual(
            ("192.168.10.20", "192.168.10.21"),
            parse_advertised_addresses("192.168.10.20,192.168.10.21,192.168.10.20"),
        )
        for invalid in ("", "127.0.0.1", "0.0.0.0", "8.8.8.8", "169.254.1.1", "224.0.0.1", "bad"):
            with self.subTest(invalid=invalid):
                with self.assertRaises(DiscoveryConfigurationError):
                    parse_advertised_addresses(invalid)

    def test_certificate_fingerprint_is_sha256_of_leaf_der(self):
        with tempfile.TemporaryDirectory() as directory:
            cert = Path(directory) / "gateway.pem"
            cert.write_text(TEST_CERTIFICATE, encoding="ascii")
            expected_der = ssl.PEM_cert_to_DER_cert(TEST_CERTIFICATE)
            self.assertEqual(
                hashlib.sha256(expected_der).hexdigest(),
                certificate_sha256(cert),
            )

    def test_service_record_enforces_identity_endpoint_and_fingerprint(self):
        record = self.make_record()
        record.validate()
        for changed in (
            {"device_id": "../main"},
            {"port": 0},
            {"tls_sha256": "not-a-fingerprint"},
            {"addresses": ("127.0.0.1",)},
            {"endpoint_path": "/admin"},
        ):
            values = {
                "device_id": record.device_id,
                "addresses": record.addresses,
                "port": record.port,
                "tls_sha256": record.tls_sha256,
                "capabilities": record.capabilities,
                "role": record.role,
                "protocol": record.protocol,
                "endpoint_path": record.endpoint_path,
            }
            values.update(changed)
            with self.subTest(changed=changed):
                with self.assertRaises(DiscoveryConfigurationError):
                    GatewayServiceRecord(**values).validate()

    def test_advertisement_matches_the_rust_dns_sd_contract(self):
        advertiser = DeviceGatewayAdvertiser(
            self.make_record(),
            zeroconf_factory=FakeZeroconf,
            service_info_factory=FakeServiceInfo,
        )
        advertiser.start()
        self.assertEqual(1, len(FakeZeroconf.instances))
        zc = FakeZeroconf.instances[0]
        self.assertEqual(["192.168.10.20"], zc.kwargs["interfaces"])
        self.assertEqual(1, len(zc.registered))
        info = zc.registered[0].kwargs
        self.assertEqual(SERVICE_TYPE, info["type_"])
        self.assertEqual(8766, info["port"])
        self.assertEqual([__import__("socket").inet_aton("192.168.10.20")], info["addresses"])
        self.assertEqual("gateway", info["properties"]["role"])
        self.assertEqual("1", info["properties"]["protocol"])
        self.assertEqual(ENDPOINT_PATH, info["properties"]["endpoint_path"])
        self.assertEqual(",".join(CAPABILITIES), info["properties"]["capabilities"])
        self.assertEqual("tls-v1", info["properties"]["transport"])
        self.assertEqual("a" * 64, info["properties"]["tls_sha256"])
        schema = __import__("json").loads(
            (ROOT / "protocol" / "agent_discovery" / "v1" / "service-advertisement.schema.json").read_text()
        )
        self.assertIn("gateway", schema["properties"]["role"]["enum"])
        self.assertEqual(ENDPOINT_PATH, schema["properties"]["endpoint_path"]["const"])

        advertiser.close()
        self.assertEqual([zc.registered[0]], zc.unregistered)
        self.assertTrue(zc.closed)
        advertiser.close()
        self.assertTrue(zc.closed)

    def test_advertiser_refuses_a_second_registration_only_once(self):
        advertiser = DeviceGatewayAdvertiser(
            self.make_record(),
            zeroconf_factory=FakeZeroconf,
            service_info_factory=FakeServiceInfo,
        )
        advertiser.start()
        advertiser.start()
        self.assertEqual(1, len(FakeZeroconf.instances))
        advertiser.close()

    def test_environment_requires_a_non_loopback_listener_and_private_address(self):
        with tempfile.TemporaryDirectory() as directory:
            cert = Path(directory) / "gateway.pem"
            cert.write_text(TEST_CERTIFICATE, encoding="ascii")
            import os
            from unittest.mock import patch

            with patch.dict(os.environ, {"AUTOMINDAI_DEVICE_GATEWAY_MDNS_ADDRESSES": "192.168.10.20"}):
                with self.assertRaises(DiscoveryConfigurationError):
                    DeviceGatewayAdvertiser.from_environment(
                        "core-1", "127.0.0.1", 8766, str(cert)
                    )
                advertiser = DeviceGatewayAdvertiser.from_environment(
                    "core-1", "0.0.0.0", 8766, str(cert)
                )
                self.assertEqual("core-1", advertiser.record.device_id)
                self.assertEqual(8766, advertiser.record.port)


class DeviceGatewayDiscoveryLifecycleTests(unittest.TestCase):
    def test_gateway_mDNS_is_disabled_by_default(self):
        import os
        from unittest.mock import patch
        from fastapi.testclient import TestClient
        import device_gateway

        with patch.dict(os.environ, {}, clear=True):
            app = device_gateway.create_app(verifier=None)
            with TestClient(app):
                self.assertIsNone(app.state.device_gateway_advertiser)

    def test_enabled_discovery_refuses_to_advertise_without_auth_or_tls_keys(self):
        import os
        from unittest.mock import patch
        from fastapi.testclient import TestClient
        import device_gateway

        class FakeVerifier:
            async def verify(self, token):
                return None

            async def authorize_target(self, principal, target, capability):
                return False

        env = {
            "AUTOMINDAI_DEVICE_GATEWAY_MDNS_ENABLED": "true",
            "AUTOMINDAI_DEVICE_GATEWAY_HOST": "0.0.0.0",
            "AUTOMINDAI_DEVICE_GATEWAY_PORT": "8766",
            "AUTOMINDAI_DEVICE_GATEWAY_TLS_CERT": "/does/not/exist/cert.pem",
            "AUTOMINDAI_DEVICE_GATEWAY_TLS_KEY": "/does/not/exist/key.pem",
        }
        with patch.dict(os.environ, env, clear=True):
            app = device_gateway.create_app(verifier=FakeVerifier())
            with self.assertRaises(RuntimeError):
                with TestClient(app):
                    self.fail("gateway must not advertise without an active TLS keypair")

        with patch.dict(os.environ, env, clear=True):
            app = device_gateway.create_app(verifier=None)
            with self.assertRaises(RuntimeError):
                with TestClient(app):
                    self.fail("gateway must not advertise without an identity verifier")

    def test_enabled_discovery_registers_and_unregisters_with_gateway_lifecycle(self):
        import os
        from unittest.mock import patch
        from fastapi.testclient import TestClient
        import device_gateway
        import device_gateway_discovery

        class FakeAdvertiser:
            def __init__(self):
                self.started = False
                self.closed = False

            def start(self):
                self.started = True

            def close(self):
                self.closed = True

        advertiser = FakeAdvertiser()
        class FakeVerifier:
            async def verify(self, token):
                return None

            async def authorize_target(self, principal, target, capability):
                return False

        with tempfile.TemporaryDirectory() as directory:
            cert = Path(directory) / "fullchain.pem"
            key = Path(directory) / "privkey.pem"
            cert.write_text(TEST_CERTIFICATE, encoding="ascii")
            key.write_text("test-only-placeholder", encoding="ascii")
            env = {
                "AUTOMINDAI_DEVICE_GATEWAY_MDNS_ENABLED": "true",
                "AUTOMINDAI_DEVICE_GATEWAY_HOST": "0.0.0.0",
                "AUTOMINDAI_DEVICE_GATEWAY_PORT": "8766",
                "AUTOMINDAI_DEVICE_GATEWAY_TLS_CERT": str(cert),
                "AUTOMINDAI_DEVICE_GATEWAY_TLS_KEY": str(key),
            }
            with patch.dict(os.environ, env, clear=True):
                with patch.object(
                    device_gateway_discovery.DeviceGatewayAdvertiser,
                    "from_environment",
                    return_value=advertiser,
                ):
                    app = device_gateway.create_app(verifier=FakeVerifier(), node_id="core-gateway")
                    with TestClient(app):
                        self.assertTrue(advertiser.started)
                        self.assertIs(app.state.device_gateway_advertiser, advertiser)
                    self.assertTrue(advertiser.closed)
                    self.assertIsNone(app.state.device_gateway_advertiser)


if __name__ == "__main__":
    unittest.main()
