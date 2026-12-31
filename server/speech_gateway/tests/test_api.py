import pytest
from dataclasses import replace
from fastapi.testclient import TestClient
from app import main

@pytest.fixture
def client(monkeypatch):
    monkeypatch.setattr(main, "settings", replace(main.settings, api_token="test-token"))
    return TestClient(main.app)

def test_health_is_liveness_only(client):
    response = client.get("/health")
    assert response.status_code == 200
    assert response.json()["status"] == "ok"

def test_status_requires_auth(client):
    assert client.get("/v1/status").status_code == 401
    assert client.get("/v1/status", headers={"Authorization":"Bearer wrong"}).status_code == 403
    assert client.get("/v1/status", headers={"Authorization":"Bearer test-token"}).status_code == 200

def test_transcription_auth_before_engine(client):
    response = client.post("/v1/audio/transcriptions", files={"file":("a.wav",b"bad","audio/wav")})
    assert response.status_code == 401

def test_tts_auth_and_schema(client):
    response = client.post("/v1/audio/speech", json={"text":"Привет"})
    assert response.status_code == 401
    response = client.post("/v1/audio/speech", json={"text":"Привет"}, headers={"Authorization":"Bearer test-token"})
    assert response.status_code == 503  # engine is lazy and configured but not loaded


def test_authorize_compares_non_ascii_token_as_bytes(monkeypatch):
    monkeypatch.setattr(main, "settings", replace(main.settings, api_token="тест-токен"))
    main.authorize("Bearer тест-токен")
