from __future__ import annotations

import json

import httpx
import pytest
from fastapi.testclient import TestClient

from app.config import Settings
from app.main import create_app


TOKEN = "t" * 48
UPSTREAM_KEY = "provider-secret-not-for-android"


def settings(**overrides) -> Settings:
    values = {
        "token": TOKEN,
        "upstream_base_url": "https://provider.example/v1",
        "upstream_api_key": UPSTREAM_KEY,
        "upstream_model": "provider-model",
        "timeout_seconds": 2.0,
        "max_response_bytes": 2048,
        "max_tokens": 2048,
    }
    values.update(overrides)
    return Settings(**values)


def request_body(**overrides):
    body = {
        "model": "android-configured-model",
        "messages": [
            {"role": "system", "content": "You are AutoMindAI."},
            {"role": "user", "content": "Привет"},
        ],
        "temperature": 0.4,
        "max_tokens": 1024,
    }
    body.update(overrides)
    return body


def test_health_is_public_liveness_only():
    with TestClient(create_app(settings())) as client:
        response = client.get("/health")
    assert response.status_code == 200
    assert response.json() == {"status": "ok", "service": "automindai-chat-gateway"}


def test_status_requires_authentication_and_does_not_expose_secret():
    with TestClient(create_app(settings())) as client:
        assert client.get("/v1/status").status_code == 401
        response = client.get("/v1/status", headers={"Authorization": f"Bearer {TOKEN}"})
    assert response.status_code == 200
    assert response.json() == {
        "configured": True,
        "upstream_model": "provider-model",
        "streaming": False,
        "max_tokens": 2048,
    }
    assert UPSTREAM_KEY not in response.text


def test_chat_authentication_is_required():
    with TestClient(create_app(settings())) as client:
        missing = client.post("/v1/chat/completions", json=request_body())
        invalid = client.post(
            "/v1/chat/completions",
            json=request_body(),
            headers={"Authorization": "Bearer wrong-token"},
        )
    assert missing.status_code == 401
    assert invalid.status_code == 403


def test_chat_proxies_standard_contract_and_keeps_provider_key_server_side():
    captured = {}
    upstream = {
        "id": "chatcmpl-test",
        "object": "chat.completion",
        "choices": [{"index": 0, "message": {"role": "assistant", "content": "Здравствуйте."}, "finish_reason": "stop"}],
    }

    def handler(request: httpx.Request) -> httpx.Response:
        captured["url"] = str(request.url)
        captured["headers"] = dict(request.headers)
        captured["body"] = json.loads(request.content)
        return httpx.Response(200, json=upstream)

    transport = httpx.MockTransport(handler)
    with TestClient(create_app(settings(), transport=transport)) as client:
        response = client.post(
            "/v1/chat/completions",
            json=request_body(),
            headers={"Authorization": f"Bearer {TOKEN}"},
        )

    assert response.status_code == 200
    assert response.json() == upstream
    assert captured["url"] == "https://provider.example/v1/chat/completions"
    assert captured["headers"]["authorization"] == f"Bearer {UPSTREAM_KEY}"
    assert captured["body"]["model"] == "provider-model"
    assert captured["body"]["messages"][1]["content"] == "Привет"
    assert captured["body"]["stream"] is False


def test_streaming_is_rejected_explicitly():
    with TestClient(create_app(settings())) as client:
        response = client.post(
            "/v1/chat/completions",
            json=request_body(stream=True),
            headers={"Authorization": f"Bearer {TOKEN}"},
        )
    assert response.status_code == 400


def test_server_token_and_upstream_configuration_are_mandatory():
    broken = settings(token="short")
    with TestClient(create_app(broken)) as client:
        response = client.post(
            "/v1/chat/completions",
            json=request_body(),
            headers={"Authorization": "Bearer short"},
        )
    assert response.status_code == 503


def test_non_tls_upstream_is_rejected_except_explicit_loopback_development():
    assert settings(upstream_base_url="http://provider.example/v1").configuration_error()
    assert settings(
        upstream_base_url="http://127.0.0.1:8080/v1",
        allow_insecure_loopback_upstream=True,
    ).configuration_error() is None
    assert settings(
        upstream_base_url="http://10.0.0.4:8080/v1",
        allow_insecure_loopback_upstream=True,
    ).configuration_error()


@pytest.mark.parametrize("url", [
    "https://user:pass@provider.example/v1",
    "https://provider.example/v1?api_key=leak",
    "https://provider.example/v1#fragment",
])
def test_upstream_url_forbids_credentials_query_and_fragment(url: str):
    assert settings(upstream_base_url=url).configuration_error()


def test_client_cannot_raise_server_token_limit():
    with TestClient(create_app(settings(max_tokens=512))) as client:
        response = client.post(
            "/v1/chat/completions",
            json=request_body(max_tokens=1024),
            headers={"Authorization": f"Bearer {TOKEN}"},
        )
    assert response.status_code == 400


def test_invalid_roles_and_extra_fields_are_rejected():
    with TestClient(create_app(settings())) as client:
        bad_role = client.post(
            "/v1/chat/completions",
            json=request_body(messages=[{"role": "tool", "content": "run command"}]),
            headers={"Authorization": f"Bearer {TOKEN}"},
        )
        extra = client.post(
            "/v1/chat/completions",
            json={**request_body(), "api_key": UPSTREAM_KEY},
            headers={"Authorization": f"Bearer {TOKEN}"},
        )
    assert bad_role.status_code == 422
    assert extra.status_code == 422


def test_upstream_error_is_sanitized():
    def handler(_: httpx.Request) -> httpx.Response:
        return httpx.Response(429, json={"error": {"message": "provider secret detail"}})

    with TestClient(create_app(settings(), transport=httpx.MockTransport(handler))) as client:
        response = client.post(
            "/v1/chat/completions",
            json=request_body(),
            headers={"Authorization": f"Bearer {TOKEN}"},
        )
    assert response.status_code == 502
    assert "provider secret detail" not in response.text


def test_upstream_timeout_maps_to_gateway_timeout():
    def handler(_: httpx.Request) -> httpx.Response:
        raise httpx.ReadTimeout("private provider endpoint detail")

    with TestClient(create_app(settings(), transport=httpx.MockTransport(handler))) as client:
        response = client.post(
            "/v1/chat/completions",
            json=request_body(),
            headers={"Authorization": f"Bearer {TOKEN}"},
        )
    assert response.status_code == 504
    assert "private provider endpoint detail" not in response.text


def test_oversized_upstream_response_is_rejected():
    def handler(_: httpx.Request) -> httpx.Response:
        return httpx.Response(200, content=b"x" * 4096)

    with TestClient(create_app(settings(max_response_bytes=1024), transport=httpx.MockTransport(handler))) as client:
        response = client.post(
            "/v1/chat/completions",
            json=request_body(),
            headers={"Authorization": f"Bearer {TOKEN}"},
        )
    assert response.status_code == 502


def test_invalid_upstream_json_is_rejected():
    def handler(_: httpx.Request) -> httpx.Response:
        return httpx.Response(200, content=b"not-json")

    with TestClient(create_app(settings(), transport=httpx.MockTransport(handler))) as client:
        response = client.post(
            "/v1/chat/completions",
            json=request_body(),
            headers={"Authorization": f"Bearer {TOKEN}"},
        )
    assert response.status_code == 502


def test_invalid_upstream_shape_is_rejected():
    def handler(_: httpx.Request) -> httpx.Response:
        return httpx.Response(200, json={"choices": "not-an-array"})

    with TestClient(create_app(settings(), transport=httpx.MockTransport(handler))) as client:
        response = client.post(
            "/v1/chat/completions",
            json=request_body(),
            headers={"Authorization": f"Bearer {TOKEN}"},
        )
    assert response.status_code == 502


def test_empty_choices_is_rejected():
    def handler(_: httpx.Request) -> httpx.Response:
        return httpx.Response(200, json={"choices": []})

    with TestClient(create_app(settings(), transport=httpx.MockTransport(handler))) as client:
        response = client.post(
            "/v1/chat/completions",
            json=request_body(),
            headers={"Authorization": f"Bearer {TOKEN}"},
        )
    assert response.status_code == 502


def test_non_text_assistant_response_is_rejected():
    def handler(_: httpx.Request) -> httpx.Response:
        return httpx.Response(200, json={"choices": [{"message": {"tool_calls": []}}]})

    with TestClient(create_app(settings(), transport=httpx.MockTransport(handler))) as client:
        response = client.post(
            "/v1/chat/completions",
            json=request_body(),
            headers={"Authorization": f"Bearer {TOKEN}"},
        )
    assert response.status_code == 502


def test_invalid_runtime_limits_disable_gateway():
    assert settings(timeout_seconds=0).configuration_error()
    assert settings(max_response_bytes=512).configuration_error()
    assert settings(max_tokens=0).configuration_error()


def test_oversized_request_body_is_rejected_before_json_parsing():
    with TestClient(create_app(settings())) as client:
        response = client.post(
            "/v1/chat/completions",
            content=b"{" + b" " * (300 * 1024) + b"}",
            headers={
                "Authorization": f"Bearer {TOKEN}",
                "Content-Type": "application/json",
            },
        )
    assert response.status_code == 413


def test_upstream_redirect_is_not_followed():
    calls = []

    def handler(request: httpx.Request) -> httpx.Response:
        calls.append(str(request.url))
        return httpx.Response(307, headers={"Location": "https://redirect.invalid/endpoint"})

    with TestClient(create_app(settings(), transport=httpx.MockTransport(handler))) as client:
        response = client.post(
            "/v1/chat/completions",
            json=request_body(),
            headers={"Authorization": f"Bearer {TOKEN}"},
        )
    assert response.status_code == 502
    assert calls == ["https://provider.example/v1/chat/completions"]
