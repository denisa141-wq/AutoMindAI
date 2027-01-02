import asyncio
import base64
import os
import subprocess
import tempfile
import unittest
from pathlib import Path
import sys
from unittest.mock import patch
from urllib.parse import parse_qs

import httpx

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import device_gateway  # noqa: E402
import device_gateway_oauth as oauth  # noqa: E402


NOW = 1_900_000_000
TOKEN = "test-device-access-token-0123456789"
CLIENT_ID = "automindai-device-gateway"
CLIENT_SECRET = "test-client-secret-that-is-long-enough"


def active_claims(**changes):
    value = {
        "active": True,
        "iss": "https://identity.example.test/",
        "aud": ["https://automindai.example.test/device-gateway"],
        "sub": "installation-subject-01",
        "iat": NOW - 30,
        "exp": NOW + 300,
        "account_id": "account-main",
        "device_id": "android-primary",
        "trusted": True,
        "capabilities": ["chat.exchange", "device.presence"],
        "target_devices": ["desktop-pc"],
    }
    value.update(changes)
    return value


class IntrospectionTransport:
    def __init__(self, responses):
        self.responses = list(responses)
        self.requests = []

    async def __call__(self, request):
        self.requests.append(request)
        response = self.responses.pop(0)
        if isinstance(response, Exception):
            raise response
        if isinstance(response, httpx.Response):
            return response
        return httpx.Response(200, headers={"content-type": "application/json"}, json=response)


def verifier_for(transport, clock=lambda: NOW):
    client = httpx.AsyncClient(
        transport=httpx.MockTransport(transport),
        follow_redirects=False,
        trust_env=False,
    )
    return oauth.OAuth2IntrospectionVerifier(
        introspection_url="https://identity.example.test/oauth2/introspect",
        issuer="https://identity.example.test/",
        audience="https://automindai.example.test/device-gateway",
        client_id=CLIENT_ID,
        client_secret=CLIENT_SECRET,
        client=client,
        clock=clock,
    )


class OAuth2IntrospectionVerifierTests(unittest.TestCase):
    def test_valid_token_uses_authenticated_post_and_maps_pairing_claims(self):
        async def run():
            transport = IntrospectionTransport([active_claims()])
            verifier = verifier_for(transport)
            principal = await verifier.verify(TOKEN)
            self.assertIsNotNone(principal)
            self.assertEqual("account-main", principal.account_id)
            self.assertEqual("android-primary", principal.device_id)
            self.assertEqual(frozenset({"chat.exchange", "device.presence"}), principal.capabilities)
            self.assertEqual(frozenset({"desktop-pc"}), principal.target_devices)

            request = transport.requests[0]
            self.assertEqual("POST", request.method)
            self.assertEqual(
                "Basic " + base64.b64encode(f"{CLIENT_ID}:{CLIENT_SECRET}".encode()).decode(),
                request.headers["authorization"],
            )
            self.assertNotIn(TOKEN, str(request.url))
            self.assertEqual(TOKEN, parse_qs(request.content.decode())["token"][0])
            self.assertEqual("access_token", parse_qs(request.content.decode())["token_type_hint"][0])
            await verifier._client.aclose()
        asyncio.run(run())

    def test_target_authorization_is_explicit_and_capability_scoped(self):
        async def run():
            transport = IntrospectionTransport([active_claims()])
            verifier = verifier_for(transport)
            principal = await verifier.verify(TOKEN)
            self.assertTrue(await verifier.authorize_target(principal, "desktop-pc", "chat.exchange"))
            self.assertFalse(await verifier.authorize_target(principal, "desktop-pc", "memory.read"))
            self.assertFalse(await verifier.authorize_target(principal, "unknown-device", "chat.exchange"))
            await verifier._client.aclose()
        asyncio.run(run())

    def test_inactive_or_invalid_identity_claims_are_rejected(self):
        invalid = [
            {"active": False},
            active_claims(iss="https://attacker.example/"),
            active_claims(aud="https://other.example/"),
            active_claims(exp=NOW),
            active_claims(iat=NOW + 61),
            active_claims(nbf=NOW + 61),
            active_claims(trusted=False),
            active_claims(account_id="../other"),
            active_claims(device_id="device with spaces"),
            active_claims(capabilities=["shell.exec"]),
            active_claims(capabilities=["chat.exchange", "chat.exchange"]),
            active_claims(target_devices=["desktop-pc", "desktop-pc"]),
            active_claims(target_devices=["android-primary"]),
            active_claims(sub=""),
            active_claims(exp=NOW + oauth.MAX_TOKEN_LIFETIME_SECONDS + 1),
        ]

        async def run():
            for claims in invalid:
                transport = IntrospectionTransport([claims])
                verifier = verifier_for(transport)
                self.assertIsNone(await verifier.verify(TOKEN), claims)
                await verifier._client.aclose()
        asyncio.run(run())

    def test_existing_session_is_rejected_when_target_grant_changes(self):
        async def run():
            original = device_gateway.DevicePrincipal(
                account_id="account-main",
                device_id="android-primary",
                expires_at=NOW + 300,
                capabilities=frozenset({"chat.exchange"}),
                trusted=True,
                target_devices=frozenset({"desktop-pc"}),
            )

            class ChangedGrantVerifier:
                async def verify(self, token):
                    return device_gateway.DevicePrincipal(
                        account_id="account-main",
                        device_id="android-primary",
                        expires_at=NOW + 300,
                        capabilities=frozenset({"chat.exchange"}),
                        trusted=True,
                        target_devices=frozenset(),
                    )

            self.assertFalse(await device_gateway._verify_current(
                ChangedGrantVerifier(), TOKEN, original
            ))
        asyncio.run(run())

    def test_provider_revocation_is_observed_on_the_next_verification(self):
        async def run():
            transport = IntrospectionTransport([active_claims(), {"active": False}])
            verifier = verifier_for(transport)
            self.assertIsNotNone(await verifier.verify(TOKEN))
            self.assertIsNone(await verifier.verify(TOKEN))
            self.assertEqual(2, len(transport.requests))
            await verifier._client.aclose()
        asyncio.run(run())

    def test_provider_failure_redirect_wrong_media_type_and_oversized_body_fail_closed(self):
        async def run():
            cases = [
                httpx.Response(302, headers={"location": "https://evil.example/"}),
                httpx.Response(200, headers={"content-type": "text/plain"}, content=b'{"active":true}'),
                httpx.Response(200, headers={"content-type": "application/json"}, content=b"x" * (oauth.MAX_RESPONSE_BYTES + 1)),
                httpx.Response(503),
                httpx.ConnectError("provider unavailable"),
            ]
            for response in cases:
                transport = IntrospectionTransport([response])
                verifier = verifier_for(transport)
                self.assertIsNone(await verifier.verify(TOKEN))
                await verifier._client.aclose()
        asyncio.run(run())

    def test_rejects_bad_token_before_network_call(self):
        async def run():
            transport = IntrospectionTransport([active_claims()])
            verifier = verifier_for(transport)
            self.assertIsNone(await verifier.verify("short"))
            self.assertEqual([], transport.requests)
            await verifier._client.aclose()
        asyncio.run(run())

    def test_configuration_requires_https_and_strong_client_secret(self):
        common = dict(
            introspection_url="https://identity.example.test/introspect",
            issuer="https://identity.example.test/",
            audience="gateway",
            client_id=CLIENT_ID,
            client_secret=CLIENT_SECRET,
        )
        for field, value in (
            ("introspection_url", "http://identity.example.test/introspect"),
            ("introspection_url", "https://user:pass@identity.example.test/introspect"),
            ("introspection_url", "https://identity.example.test/introspect?token=leak"),
            ("issuer", "http://identity.example.test/"),
            ("client_secret", "short"),
        ):
            with self.subTest(field=field, value=value):
                with self.assertRaises(ValueError):
                    oauth.OAuth2IntrospectionVerifier(**{**common, field: value})

    def test_app_lifespan_closes_the_owned_identity_http_client(self):
        async def run():
            verifier = oauth.OAuth2IntrospectionVerifier(
                introspection_url="https://identity.example.test/introspect",
                issuer="https://identity.example.test/",
                audience="gateway",
                client_id=CLIENT_ID,
                client_secret=CLIENT_SECRET,
            )
            with tempfile.TemporaryDirectory() as directory:
                app = device_gateway.create_app(
                    verifier, state_db_path=str(Path(directory) / "gateway.sqlite3")
                )
                async with app.router.lifespan_context(app):
                    self.assertFalse(verifier._client.is_closed)
                self.assertTrue(verifier._client.is_closed)
        asyncio.run(run())

    def test_script_entrypoint_preserves_device_principal_class_identity(self):
        script = f"""
import importlib.util
import sys
sys.path.insert(0, {str(ROOT / "tools")!r})
spec = importlib.util.spec_from_file_location("__main__", {str(ROOT / "tools" / "device_gateway.py")!r})
module = importlib.util.module_from_spec(spec)
sys.modules["__main__"] = module
sys.modules.pop("device_gateway", None)
try:
    spec.loader.exec_module(module)
except SystemExit as exc:
    if "Refusing startup" not in str(exc):
        raise
import device_gateway_oauth
assert device_gateway_oauth.DevicePrincipal is module.DevicePrincipal
"""
        environment = os.environ.copy()
        for name in (
            "AUTOMINDAI_DEVICE_TOKEN_VERIFIER_FACTORY",
            "AUTOMINDAI_DEVICE_GATEWAY_TLS_CERT",
            "AUTOMINDAI_DEVICE_GATEWAY_TLS_KEY",
            "AUTOMINDAI_DEVICE_GATEWAY_STATE_DB",
        ):
            environment.pop(name, None)
        result = subprocess.run(
            [sys.executable, "-c", script],
            cwd=ROOT,
            env=environment,
            capture_output=True,
            text=True,
            timeout=10,
        )
        self.assertEqual(0, result.returncode, result.stderr)

    def test_production_identity_verifier_requires_persistent_gateway_state(self):
        async def run():
            verifier = oauth.OAuth2IntrospectionVerifier(
                introspection_url="https://identity.example.test/introspect",
                issuer="https://identity.example.test/",
                audience="gateway",
                client_id=CLIENT_ID,
                client_secret=CLIENT_SECRET,
            )
            with self.assertRaisesRegex(RuntimeError, "AUTOMINDAI_DEVICE_GATEWAY_STATE_DB"):
                device_gateway.create_app(verifier)
            await verifier.aclose()
        asyncio.run(run())

    def test_environment_factory_fails_closed_when_identity_configuration_is_missing(self):
        names = (
            "AUTOMINDAI_DEVICE_IDP_INTROSPECTION_URL",
            "AUTOMINDAI_DEVICE_IDP_ISSUER",
            "AUTOMINDAI_DEVICE_IDP_AUDIENCE",
            "AUTOMINDAI_DEVICE_IDP_CLIENT_ID",
            "AUTOMINDAI_DEVICE_IDP_CLIENT_SECRET",
        )
        with patch.dict(os.environ, {}, clear=False):
            for name in names:
                os.environ.pop(name, None)
            with self.assertRaisesRegex(RuntimeError, "Missing Device Gateway identity settings"):
                oauth.build_verifier()


if __name__ == "__main__":
    unittest.main()
