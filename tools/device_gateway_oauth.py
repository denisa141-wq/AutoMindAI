#!/usr/bin/env python3
"""OAuth 2.0 RFC 7662 introspection adapter for the Device Gateway.

The authorization server remains the source of truth for token signature,
expiry, revocation, account/device pairing, capability grants and target grants.
Every verification performs a fresh HTTPS introspection request; failures deny
access. No token or introspection response is logged or cached.
"""
from __future__ import annotations

import json
import os
import time
from typing import Callable
from urllib.parse import urlsplit

import httpx

from device_gateway import (
    DEVICE_RE,
    TOKEN_RE,
    TYPE_CAPABILITY_KIND,
    DevicePrincipal,
)


MAX_RESPONSE_BYTES = 64 * 1024
MAX_TOKEN_LIFETIME_SECONDS = 24 * 60 * 60
MAX_CAPABILITIES = frozenset(capability for capability, _kind in TYPE_CAPABILITY_KIND.values())


def _https_endpoint(value: str, name: str) -> str:
    if not isinstance(value, str) or not value or len(value) > 2048:
        raise ValueError(f"{name} must be a valid HTTPS URL")
    parsed = urlsplit(value)
    try:
        port = parsed.port
    except ValueError as exc:
        raise ValueError(f"{name} has an invalid port") from exc
    if (
        parsed.scheme != "https"
        or not parsed.hostname
        or parsed.username is not None
        or parsed.password is not None
        or parsed.query
        or parsed.fragment
        or (port is not None and not 1 <= port <= 65535)
    ):
        raise ValueError(f"{name} must use HTTPS without user-info, query or fragment")
    return value


def _timestamp(value: object) -> int | None:
    if isinstance(value, bool) or not isinstance(value, int) or value <= 0:
        return None
    return value


class OAuth2IntrospectionVerifier:
    """Fail-closed RFC 7662 verifier with explicit AutoMindAI pairing claims."""

    requires_durable_state = True

    def __init__(
        self,
        *,
        introspection_url: str,
        issuer: str,
        audience: str,
        client_id: str,
        client_secret: str,
        client: httpx.AsyncClient | None = None,
        clock: Callable[[], float] = time.time,
    ) -> None:
        self.introspection_url = _https_endpoint(introspection_url, "introspection URL")
        self.issuer = _https_endpoint(issuer, "issuer")
        if not isinstance(audience, str) or not audience or len(audience) > 512:
            raise ValueError("audience must be a non-empty service identifier")
        if not isinstance(client_id, str) or not client_id or len(client_id) > 256:
            raise ValueError("client_id must be a non-empty identifier")
        if not isinstance(client_secret, str) or not 16 <= len(client_secret) <= 4096:
            raise ValueError("client_secret must contain between 16 and 4096 characters")
        self.audience = audience
        self.client_id = client_id
        self._client_secret = client_secret
        self._clock = clock
        self._owns_client = client is None
        self._client = client or httpx.AsyncClient(
            timeout=httpx.Timeout(5.0, connect=2.0),
            limits=httpx.Limits(max_connections=32, max_keepalive_connections=16),
            verify=True,
            trust_env=False,
            follow_redirects=False,
        )

    async def _introspect(self, token: str) -> dict | None:
        if not isinstance(token, str) or not TOKEN_RE.fullmatch(token):
            return None
        try:
            async with self._client.stream(
                "POST",
                self.introspection_url,
                data={"token": token, "token_type_hint": "access_token"},
                auth=(self.client_id, self._client_secret),
                headers={"Accept": "application/json"},
            ) as response:
                if response.status_code != 200:
                    return None
                media_type = response.headers.get("content-type", "").split(";", 1)[0].strip().lower()
                if media_type != "application/json":
                    return None
                body = bytearray()
                async for chunk in response.aiter_bytes():
                    if len(body) + len(chunk) > MAX_RESPONSE_BYTES:
                        return None
                    body.extend(chunk)
            value = json.loads(body.decode("utf-8"))
            return value if isinstance(value, dict) else None
        except (httpx.HTTPError, UnicodeDecodeError, json.JSONDecodeError, ValueError, OSError):
            return None
        except Exception:
            # Provider failures, malformed transports and unexpected response
            # types must never turn into an authentication success.
            return None

    def _principal(self, claims: dict) -> DevicePrincipal | None:
        if claims.get("active") is not True or claims.get("iss") != self.issuer:
            return None

        audience = claims.get("aud")
        if isinstance(audience, str):
            audience_matches = audience == self.audience
        elif isinstance(audience, list):
            audience_matches = self.audience in audience and all(
                isinstance(item, str) for item in audience
            )
        else:
            audience_matches = False
        if not audience_matches:
            return None

        now = int(self._clock())
        expires_at = _timestamp(claims.get("exp"))
        issued_at = _timestamp(claims.get("iat"))
        not_before = claims.get("nbf")
        if (
            expires_at is None
            or issued_at is None
            or expires_at <= now
            or issued_at > now + 60
            or expires_at <= issued_at
            or expires_at - issued_at > MAX_TOKEN_LIFETIME_SECONDS
            or (not_before is not None and (
                _timestamp(not_before) is None or not_before > now + 60
            ))
        ):
            return None

        subject = claims.get("sub")
        account_id = claims.get("account_id")
        device_id = claims.get("device_id")
        if (
            not isinstance(subject, str) or not subject or len(subject) > 256
            or not isinstance(account_id, str) or not DEVICE_RE.fullmatch(account_id)
            or not isinstance(device_id, str) or not DEVICE_RE.fullmatch(device_id)
            or claims.get("trusted") is not True
        ):
            return None

        capabilities = claims.get("capabilities")
        targets = claims.get("target_devices")
        if (
            not isinstance(capabilities, list)
            or not capabilities
            or len(capabilities) > len(MAX_CAPABILITIES)
            or any(not isinstance(item, str) or item not in MAX_CAPABILITIES for item in capabilities)
            or len(set(capabilities)) != len(capabilities)
            or not isinstance(targets, list)
            or len(targets) > 128
            or any(not isinstance(item, str) or not DEVICE_RE.fullmatch(item) for item in targets)
            or len(set(targets)) != len(targets)
            or device_id in targets
        ):
            return None

        return DevicePrincipal(
            account_id=account_id,
            device_id=device_id,
            expires_at=float(expires_at),
            capabilities=frozenset(capabilities),
            trusted=True,
            target_devices=frozenset(targets),
        )

    async def verify(self, token: str) -> DevicePrincipal | None:
        claims = await self._introspect(token)
        return self._principal(claims) if claims is not None else None

    async def authorize_target(
        self, principal: DevicePrincipal, target_device_id: str, capability: str
    ) -> bool:
        return (
            isinstance(principal, DevicePrincipal)
            and principal.active(self._clock())
            and principal.trusted
            and target_device_id in principal.target_devices
            and capability in principal.capabilities
        )

    async def aclose(self) -> None:
        if self._owns_client:
            await self._client.aclose()


def build_verifier() -> OAuth2IntrospectionVerifier:
    """Factory referenced by AUTOMINDAI_DEVICE_TOKEN_VERIFIER_FACTORY."""
    names = {
        "introspection_url": "AUTOMINDAI_DEVICE_IDP_INTROSPECTION_URL",
        "issuer": "AUTOMINDAI_DEVICE_IDP_ISSUER",
        "audience": "AUTOMINDAI_DEVICE_IDP_AUDIENCE",
        "client_id": "AUTOMINDAI_DEVICE_IDP_CLIENT_ID",
        "client_secret": "AUTOMINDAI_DEVICE_IDP_CLIENT_SECRET",
    }
    values = {field: os.environ.get(variable, "") for field, variable in names.items()}
    missing = [variable for field, variable in names.items() if not values[field]]
    if missing:
        raise RuntimeError("Missing Device Gateway identity settings: " + ", ".join(missing))
    return OAuth2IntrospectionVerifier(**values)
