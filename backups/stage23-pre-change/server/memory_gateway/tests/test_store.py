from types import SimpleNamespace, ModuleType
import importlib
import sys

import pytest


class FakeResult:
    def __init__(self, rows):
        self._rows = rows

    def mappings(self):
        return self

    def all(self):
        return self._rows


class FakeConnection:
    def __init__(self, rows):
        self.rows = rows
        self.statement = None
        self.params = None

    def execute(self, statement, params):
        self.statement = str(statement)
        self.params = params
        return FakeResult(self.rows)


class FakeBegin:
    def __init__(self, connection):
        self.connection = connection

    def __enter__(self):
        return self.connection

    def __exit__(self, *_):
        return False


class FakeEngine:
    def __init__(self, connection):
        self.connection = connection

    def begin(self):
        return FakeBegin(self.connection)


class FakeQdrant:
    def __init__(self, points):
        self.points = points
        self.kwargs = None

    def query_points(self, **kwargs):
        self.kwargs = kwargs
        return SimpleNamespace(points=self.points)


def test_search_uses_qdrant_ids_but_postgres_as_note_source(monkeypatch):
    fake_qdrant = ModuleType("qdrant_client")
    fake_qdrant.QdrantClient = object
    fake_qdrant.models = SimpleNamespace()
    monkeypatch.setitem(sys.modules, "qdrant_client", fake_qdrant)
    sys.modules.pop("app.store", None)
    MemoryStore = importlib.import_module("app.store").MemoryStore
    note_id = "a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1"
    points = [SimpleNamespace(id=note_id, score=0.91),
              SimpleNamespace(id="00000000-0000-0000-0000-000000000001", score=0.82)]
    rows = [{"id": note_id, "title": "Current title", "body": "Current body",
             "device_id": "device-123", "updated_at": 1234}]
    connection = FakeConnection(rows)
    store = MemoryStore.__new__(MemoryStore)
    store.settings = SimpleNamespace(qdrant_collection="notes")
    store.qdrant = FakeQdrant(points)
    store.engine = FakeEngine(connection)

    result = store.search([0.1, 0.2], 5)

    assert store.qdrant.kwargs["query"] == [0.1, 0.2]
    assert store.qdrant.kwargs["with_payload"] is False
    assert "deleted_at IS NULL" in connection.statement
    assert result == [{"id": note_id, "score": 0.91, "title": "Current title",
                       "body": "Current body", "device_id": "device-123", "updated_at": 1234}]
