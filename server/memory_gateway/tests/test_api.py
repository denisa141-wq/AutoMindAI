import importlib
import sys
import types
from types import SimpleNamespace
from unittest.mock import Mock

import pytest
from fastapi.testclient import TestClient


@pytest.fixture()
def api(monkeypatch):
    fake_store = Mock()
    fake_store.initialize = Mock()
    fake_store.close = Mock()
    fake_store.upsert = Mock()
    fake_store.search.return_value = []
    fake_embedder = Mock()
    fake_embedder.encode.return_value = [0.0] * 384

    store_module = types.ModuleType("app.store")
    store_module.MemoryStore = lambda settings: fake_store
    embed_module = types.ModuleType("app.embeddings")
    embed_module.EmbeddingEngine = lambda *args, **kwargs: fake_embedder
    monkeypatch.setitem(sys.modules, "app.store", store_module)
    monkeypatch.setitem(sys.modules, "app.embeddings", embed_module)
    sys.modules.pop("app.main", None)
    module = importlib.import_module("app.main")
    monkeypatch.setattr(module, "settings", SimpleNamespace(token="test-token", embedding_model="fake-model", vector_size=384, max_body_chars=20000))
    with TestClient(module.app) as client:
        yield client, fake_store, fake_embedder


def test_memory_write_generates_server_side_embedding(api):
    client, store, embedder = api
    response = client.post(
        "/v1/memory/notes",
        headers={"Authorization": "Bearer test-token"},
        json={
            "id": "a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1",
            "device_id": "device-123",
            "title": "Двигатель",
            "body": "Проверка давления масла",
            "updated_at": 1760000000000,
        },
    )
    assert response.status_code == 200, response.text
    assert response.json()["stored"] is True
    embedder.encode.assert_called_once_with("Двигатель\nПроверка давления масла")
    store.upsert.assert_called_once()


def test_authentication_blocks_embedding_and_storage(api):
    client, store, embedder = api
    response = client.post(
        "/v1/memory/search",
        json={"query": "проверка", "limit": 5},
    )
    assert response.status_code == 401
    embedder.encode.assert_not_called()
    store.search.assert_not_called()


def test_search_uses_server_side_embedding(api):
    client, store, embedder = api
    response = client.post(
        "/v1/memory/search",
        headers={"Authorization": "Bearer test-token"},
        json={"query": "  ошибка двигателя ", "limit": 3},
    )
    assert response.status_code == 200, response.text
    embedder.encode.assert_called_once_with("ошибка двигателя")
    store.search.assert_called_once_with([0.0] * 384, 3)


def test_memory_delete_is_authenticated_and_owner_scoped(api):
    client, store, embedder = api
    note_id = "a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1"
    response = client.request(
        "DELETE",
        f"/v1/memory/notes/{note_id}",
        headers={"Authorization": "Bearer test-token"},
        json={"device_id": "device-123", "deleted_at": 1760000000000},
    )
    assert response.status_code == 200, response.text
    assert response.json()["deleted"] is True
    store.delete.assert_called_once_with(note_id, "device-123", 1760000000000)


def test_memory_delete_requires_authentication(api):
    client, store, embedder = api
    response = client.request(
        "DELETE",
        "/v1/memory/notes/a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1",
        json={"device_id": "device-123", "deleted_at": 1760000000000},
    )
    assert response.status_code == 401
    store.delete.assert_not_called()


def test_memory_delete_rejects_invalid_uuid(api):
    client, store, embedder = api
    response = client.request(
        "DELETE",
        "/v1/memory/notes/not-a-uuid",
        headers={"Authorization": "Bearer test-token"},
        json={"device_id": "device-123", "deleted_at": 1760000000000},
    )
    assert response.status_code == 422
    store.delete.assert_not_called()


def test_memory_upsert_reports_stale_or_foreign_write_rejection(api):
    client, store, embedder = api
    store.upsert.return_value = False
    response = client.post(
        "/v1/memory/notes",
        headers={"Authorization": "Bearer test-token"},
        json={
            "id": "a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1",
            "device_id": "device-123",
            "title": "Двигатель",
            "body": "Устаревшая версия",
            "updated_at": 1760000000000,
        },
    )
    assert response.status_code == 200
    assert response.json()["stored"] is False


def test_auth_compares_non_ascii_token_as_bytes(api):
    _, _, _ = api
    import sys
    module = sys.modules["app.main"]
    module.settings.token = "тест-токен"
    module.auth("Bearer тест-токен")


def test_outbox_diagnostics_requires_authentication(api):
    client, store, _ = api
    response = client.get("/v1/ops/outbox")
    assert response.status_code == 401
    store.outbox_status.assert_not_called()


def test_outbox_diagnostics_returns_store_status(api):
    client, store, _ = api
    expected = {
        "pending_count": 2,
        "dead_lettered_count": 1,
        "processed_count": 8,
        "oldest_pending_age_seconds": 12,
        "max_pending_attempts": 3,
        "dead_letters": [],
    }
    store.outbox_status.return_value = expected
    response = client.get(
        "/v1/ops/outbox", headers={"Authorization": "Bearer test-token"}
    )
    assert response.status_code == 200
    assert response.json() == expected
    store.outbox_status.assert_called_once_with()


def test_reconciliation_requires_authentication(api):
    client, store, embedder = api
    response = client.post("/v1/ops/reconcile", json={"limit": 8})
    assert response.status_code == 401
    store.reconciliation_candidates.assert_not_called()
    embedder.encode.assert_not_called()


def test_reconciliation_batches_current_notes_and_preserves_cursor(api):
    client, store, embedder = api
    active_id = "a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1"
    deleted_id = "b2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a2"
    extra_id = "c2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a3"
    store.reconciliation_candidates.return_value = [
        {"id": active_id, "device_id": "device-123", "title": "title", "body": "body",
         "updated_at": 1234, "deleted_at": None},
        {"id": deleted_id, "device_id": "device-123", "title": "old", "body": "old",
         "updated_at": 1235, "deleted_at": 1235},
        {"id": extra_id, "device_id": "device-123", "title": "next", "body": "next",
         "updated_at": 1236, "deleted_at": None},
    ]
    store.enqueue_reconciliation_batch.return_value = {
        "enqueued": 2, "upserts": 1, "deletes": 1, "skipped_changed": 0,
    }

    response = client.post(
        "/v1/ops/reconcile",
        headers={"Authorization": "Bearer test-token"},
        json={"limit": 2},
    )

    assert response.status_code == 200, response.text
    assert response.json() == {
        "scanned": 2, "has_more": True, "next_cursor": deleted_id,
        "enqueued": 2, "upserts": 1, "deletes": 1, "skipped_changed": 0,
    }
    embedder.encode.assert_called_once_with("title\nbody")
    queued = store.enqueue_reconciliation_batch.call_args.args[0]
    assert len(queued) == 2
    assert queued[0]["vector"] == [0.0] * 384
    assert "vector" not in queued[1]
    store.reconciliation_candidates.assert_called_once_with(3, None)


def test_reconciliation_rejects_invalid_cursor_before_store_access(api):
    client, store, embedder = api
    response = client.post(
        "/v1/ops/reconcile",
        headers={"Authorization": "Bearer test-token"},
        json={"after_id": "not-a-uuid"},
    )
    assert response.status_code == 422
    store.reconciliation_candidates.assert_not_called()
    embedder.encode.assert_not_called()
