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
    store.settings = SimpleNamespace(qdrant_collection="notes", vector_size=2)
    store.qdrant = FakeQdrant(points)
    store.engine = FakeEngine(connection)

    result = store.search([0.1, 0.2], 5)

    assert store.qdrant.kwargs["query"] == [0.1, 0.2]
    assert store.qdrant.kwargs["with_payload"] is False
    assert "deleted_at IS NULL" in connection.statement
    assert result == [{"id": note_id, "score": 0.91, "title": "Current title",
                       "body": "Current body", "device_id": "device-123", "updated_at": 1234}]


def test_search_rejects_wrong_embedding_dimension(monkeypatch):
    fake_qdrant = ModuleType("qdrant_client")
    fake_qdrant.QdrantClient = object
    fake_qdrant.models = SimpleNamespace()
    monkeypatch.setitem(sys.modules, "qdrant_client", fake_qdrant)
    sys.modules.pop("app.store", None)
    MemoryStore = importlib.import_module("app.store").MemoryStore
    store = MemoryStore.__new__(MemoryStore)
    store.settings = SimpleNamespace(qdrant_collection="notes", vector_size=3)
    store.qdrant = FakeQdrant([])
    store.engine = FakeEngine(FakeConnection([]))

    with pytest.raises(ValueError, match="dimension"):
        store.search([0.1, 0.2], 5)
    assert store.qdrant.kwargs is None


def test_search_rejects_non_finite_embedding(monkeypatch):
    fake_qdrant = ModuleType("qdrant_client")
    fake_qdrant.QdrantClient = object
    fake_qdrant.models = SimpleNamespace()
    monkeypatch.setitem(sys.modules, "qdrant_client", fake_qdrant)
    sys.modules.pop("app.store", None)
    MemoryStore = importlib.import_module("app.store").MemoryStore
    store = MemoryStore.__new__(MemoryStore)
    store.settings = SimpleNamespace(qdrant_collection="notes", vector_size=2)
    store.qdrant = FakeQdrant([])
    store.engine = FakeEngine(FakeConnection([]))

    with pytest.raises(ValueError, match="finite"):
        store.search([0.1, float("nan")], 5)
    assert store.qdrant.kwargs is None


class FakeMutationResult:
    def __init__(self, rowcount):
        self.rowcount = rowcount


class MutationConnection:
    def __init__(self, rowcount=1):
        self.rowcount = rowcount
        self.executed = False

    def execute(self, statement, params):
        self.executed = True
        return FakeMutationResult(self.rowcount)


class TrackingBegin:
    def __init__(self, connection, events):
        self.connection = connection
        self.events = events

    def __enter__(self):
        self.events.append("transaction-enter")
        return self.connection

    def __exit__(self, exc_type, *_):
        self.events.append("transaction-rollback" if exc_type else "transaction-commit")
        return False


class MutationEngine:
    def __init__(self, connection, events):
        self.connection = connection
        self.events = events

    def begin(self):
        return TrackingBegin(self.connection, self.events)


class MutationQdrant:
    def __init__(self, events, fail=False):
        self.events = events
        self.fail = fail

    def upsert(self, **kwargs):
        self.events.append("qdrant-upsert")
        if self.fail:
            raise RuntimeError("qdrant unavailable")

    def delete(self, **kwargs):
        self.events.append("qdrant-delete")
        if self.fail:
            raise RuntimeError("qdrant unavailable")


def load_store_module(monkeypatch):
    fake_qdrant = ModuleType("qdrant_client")
    fake_qdrant.QdrantClient = object
    fake_qdrant.models = SimpleNamespace(
        PointStruct=lambda **kwargs: kwargs,
        PointIdsList=lambda **kwargs: kwargs,
    )
    monkeypatch.setitem(sys.modules, "qdrant_client", fake_qdrant)
    sys.modules.pop("app.store", None)
    return importlib.import_module("app.store").MemoryStore


def test_upsert_keeps_qdrant_write_inside_database_transaction(monkeypatch):
    MemoryStore = load_store_module(monkeypatch)
    events = []
    store = MemoryStore.__new__(MemoryStore)
    store.settings = SimpleNamespace(qdrant_collection="notes", vector_size=2)
    store.engine = MutationEngine(MutationConnection(1), events)
    store.qdrant = MutationQdrant(events)

    accepted = store.upsert("a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1",
                            "device-123", "title", "body", 1234, [0.1, 0.2])

    assert accepted is True
    assert events == ["transaction-enter", "qdrant-upsert", "transaction-commit"]


def test_upsert_rolls_back_database_when_qdrant_write_fails(monkeypatch):
    MemoryStore = load_store_module(monkeypatch)
    events = []
    store = MemoryStore.__new__(MemoryStore)
    store.settings = SimpleNamespace(qdrant_collection="notes", vector_size=2)
    store.engine = MutationEngine(MutationConnection(1), events)
    store.qdrant = MutationQdrant(events, fail=True)

    with pytest.raises(RuntimeError, match="qdrant unavailable"):
        store.upsert("a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1",
                     "device-123", "title", "body", 1234, [0.1, 0.2])

    assert events == ["transaction-enter", "qdrant-upsert", "transaction-rollback"]


def test_delete_keeps_qdrant_mutation_inside_database_transaction(monkeypatch):
    MemoryStore = load_store_module(monkeypatch)
    events = []
    store = MemoryStore.__new__(MemoryStore)
    store.settings = SimpleNamespace(qdrant_collection="notes", vector_size=2)
    store.engine = MutationEngine(MutationConnection(1), events)
    store.qdrant = MutationQdrant(events)

    changed = store.delete("a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1", "device-123", 1234)

    assert changed is True
    assert events == ["transaction-enter", "qdrant-delete", "transaction-commit"]


def test_upsert_rejects_invalid_vector_before_database_write(monkeypatch):
    MemoryStore = load_store_module(monkeypatch)
    events = []
    connection = MutationConnection(1)
    store = MemoryStore.__new__(MemoryStore)
    store.settings = SimpleNamespace(qdrant_collection="notes", vector_size=3)
    store.engine = MutationEngine(connection, events)
    store.qdrant = MutationQdrant(events)

    with pytest.raises(ValueError, match="dimension"):
        store.upsert("a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1",
                     "device-123", "title", "body", 1234, [0.1, 0.2])

    assert events == []
    assert connection.executed is False
