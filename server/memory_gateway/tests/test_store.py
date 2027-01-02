from types import SimpleNamespace, ModuleType
import importlib
import json
import sys

import pytest


class FakeResult:
    def __init__(self, rows):
        self._rows = rows

    def mappings(self):
        return self

    def all(self):
        return self._rows

    def first(self):
        return self._rows[0] if self._rows else None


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
    def __init__(self, rowcount=1, rows=None):
        self.rowcount = rowcount
        self._rows = rows or []

    def mappings(self):
        return self

    def all(self):
        return self._rows

    def first(self):
        return self._rows[0] if self._rows else None


class OutboxConnection:
    def __init__(self, events):
        self.events = events
        self.pending = []
        self.next_id = 1
        self.last_update_sql = None
        self.last_update_params = None

    def execute(self, statement, params):
        sql = str(statement)
        if "SELECT event_id, note_id, operation, vector, payload" in sql:
            rows = self.pending[:1]
            return FakeMutationResult(rows=rows)
        if "INSERT INTO knowledge_notes" in sql:
            self.events.append("note-write")
            return FakeMutationResult(rowcount=1)
        if "INSERT INTO memory_outbox" in sql:
            self.events.append("outbox-enqueue")
            event = {
                "event_id": self.next_id,
                "note_id": params["id"],
                "operation": "delete" if "'delete'" in sql else "upsert",
                "vector": json.loads(params["vector"]) if params.get("vector") else None,
                "payload": json.loads(params["payload"]) if params.get("payload") else None,
                "attempts": 0,
            }
            self.next_id += 1
            self.pending.append(event)
            return FakeMutationResult(rowcount=1)
        if "UPDATE memory_outbox" in sql:
            self.last_update_sql = sql
            self.last_update_params = params
            event_id = params["event_id"]
            for event in self.pending:
                if event["event_id"] == event_id and "attempts = attempts + 1" in sql:
                    event["attempts"] += 1
            if "processed_at = now()" in sql:
                self.pending = [e for e in self.pending if e["event_id"] != event_id]
            return FakeMutationResult(rowcount=1)
        if "UPDATE knowledge_notes" in sql:
            self.events.append("note-delete")
            return FakeMutationResult(rowcount=1)
        raise AssertionError(f"Unexpected SQL: {sql}")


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


def make_mutation_store(monkeypatch, fail=False):
    MemoryStore = load_store_module(monkeypatch)
    events = []
    connection = OutboxConnection(events)
    store = MemoryStore.__new__(MemoryStore)
    store.settings = SimpleNamespace(qdrant_collection="notes", vector_size=2)
    store.engine = MutationEngine(connection, events)
    store.qdrant = MutationQdrant(events, fail=fail)
    return store, connection, events


def test_upsert_commits_note_and_outbox_before_qdrant_delivery(monkeypatch):
    store, connection, events = make_mutation_store(monkeypatch)
    captured = {}
    original_execute = connection.execute

    def capture(statement, params):
        sql = str(statement)
        if "INSERT INTO knowledge_notes" in sql:
            captured["sql"] = sql
        return original_execute(statement, params)

    connection.execute = capture
    accepted = store.upsert("a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1",
                            "device-123", "title", "body", 1234, [0.1, 0.2])

    assert accepted is True
    assert "updated_at=EXCLUDED.updated_at" in captured["sql"]
    assert "updated_at=EXCLUDED.updated," not in captured["sql"]
    assert events == [
        "transaction-enter", "note-write", "outbox-enqueue", "transaction-commit",
        "transaction-enter", "qdrant-upsert", "transaction-commit",
    ]
    assert connection.pending == []


def test_qdrant_failure_keeps_durable_outbox_event_for_retry(monkeypatch):
    store, connection, events = make_mutation_store(monkeypatch, fail=True)

    accepted = store.upsert("a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1",
                            "device-123", "title", "body", 1234, [0.1, 0.2])

    assert accepted is True  # PostgreSQL note + outbox were committed.
    assert len(connection.pending) == 1
    assert events.count("qdrant-upsert") == 1


def test_delete_enqueues_tombstone_delivery(monkeypatch):
    store, connection, events = make_mutation_store(monkeypatch)

    changed = store.delete("a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1",
                           "device-123", 1234)

    assert changed is True
    assert events == [
        "transaction-enter", "note-delete", "outbox-enqueue", "transaction-commit",
        "transaction-enter", "qdrant-delete", "transaction-commit",
    ]
    assert connection.pending == []


def test_process_outbox_rejects_invalid_batch_size(monkeypatch):
    store, _, _ = make_mutation_store(monkeypatch)
    with pytest.raises(ValueError, match="batch size"):
        store.process_outbox(0)


def test_upsert_rejects_invalid_vector_before_database_write(monkeypatch):
    store, connection, events = make_mutation_store(monkeypatch)
    store.settings.vector_size = 3

    with pytest.raises(ValueError, match="dimension"):
        store.upsert("a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1",
                     "device-123", "title", "body", 1234, [0.1, 0.2])

    assert events == []
    assert connection.pending == []


def test_outbox_retries_pending_event_after_qdrant_recovers(monkeypatch):
    store, connection, events = make_mutation_store(monkeypatch, fail=True)

    store.upsert("a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1",
                 "device-123", "title", "body", 1234, [0.1, 0.2])
    assert len(connection.pending) == 1

    store.qdrant.fail = False
    result = store.process_outbox(limit=8)

    assert result == {"delivered": 1, "failed": 0, "dead_lettered": 0}
    assert connection.pending == []


def test_outbox_query_preserves_per_note_event_order(monkeypatch):
    store, connection, events = make_mutation_store(monkeypatch)
    original_execute = connection.execute
    captured = {}

    def capture(statement, params):
        if "SELECT event_id, note_id, operation, vector, payload" in str(statement):
            captured["sql"] = str(statement)
        return original_execute(statement, params)

    connection.execute = capture
    store.process_outbox(limit=8)

    assert "older.event_id < current.event_id" in captured["sql"]
    assert "older.processed_at IS NULL" in captured["sql"]
    assert "older.dead_lettered_at IS NULL" in captured["sql"]
    assert "current.dead_lettered_at IS NULL" in captured["sql"]
    assert "FOR UPDATE OF current SKIP LOCKED" in captured["sql"]


def test_outbox_failure_uses_bounded_exponential_backoff(monkeypatch):
    store, connection, _ = make_mutation_store(monkeypatch, fail=True)
    captured = {}
    original_execute = connection.execute

    def capture(statement, params):
        if "UPDATE memory_outbox" in str(statement):
            captured["sql"] = str(statement)
        return original_execute(statement, params)

    connection.execute = capture
    store.upsert("a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1",
                 "device-123", "title", "body", 1234, [0.1, 0.2])

    assert "next_attempt_at" in captured["sql"]
    assert "LEAST(300" in captured["sql"]


def test_outbox_quarantines_event_after_max_attempts(monkeypatch):
    store, connection, events = make_mutation_store(monkeypatch, fail=True)
    store.upsert("a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1",
                 "device-123", "title", "body", 1234, [0.1, 0.2])
    assert connection.pending[0]["attempts"] == 1

    # Model the retry counter immediately before the final permitted attempt.
    connection.pending[0]["attempts"] = 11
    connection.pending[0]["next_attempt_at"] = "due"
    result = store.process_outbox(1)

    assert result == {"delivered": 0, "failed": 1, "dead_lettered": 1}
    assert connection.pending[0]["attempts"] == 12
    assert "dead_lettered_at = CASE" in connection.last_update_sql
    assert "dead_letter_reason = CASE" in connection.last_update_sql
    assert connection.last_update_params["max_attempts"] == 12


def test_outbox_status_validates_dead_letter_limit(monkeypatch):
    store, _, _ = make_mutation_store(monkeypatch)
    with pytest.raises(ValueError, match="Dead-letter limit"):
        store.outbox_status(0)


def test_outbox_status_reports_counts_and_bounded_dead_letters(monkeypatch):
    fake_qdrant = ModuleType("qdrant_client")
    fake_qdrant.QdrantClient = object
    fake_qdrant.models = SimpleNamespace()
    monkeypatch.setitem(sys.modules, "qdrant_client", fake_qdrant)
    sys.modules.pop("app.store", None)
    MemoryStore = importlib.import_module("app.store").MemoryStore

    class StatusConnection:
        def __init__(self):
            self.calls = []
        def execute(self, statement, params=None):
            sql = str(statement)
            self.calls.append((sql, params))
            if "pending_count" in sql:
                return FakeMutationResult(rows=[{
                    "pending_count": 3, "dead_lettered_count": 2,
                    "processed_count": 9, "oldest_pending_age_seconds": 45,
                    "max_pending_attempts": 4,
                }])
            return FakeMutationResult(rows=[{
                "event_id": 77, "note_id": "a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1",
                "operation": "upsert", "attempts": 12,
                "reason": "RuntimeError", "dead_lettered_at": "2026-12-30 10:00:00+00",
            }])

    connection = StatusConnection()
    store = MemoryStore.__new__(MemoryStore)
    store.engine = FakeEngine(connection)
    result = store.outbox_status(5)

    assert result["pending_count"] == 3
    assert result["dead_lettered_count"] == 2
    assert result["processed_count"] == 9
    assert result["oldest_pending_age_seconds"] == 45
    assert result["max_pending_attempts"] == 4
    assert len(result["dead_letters"]) == 1
    assert connection.calls[1][1] == {"limit": 5}
    assert "body" not in result["dead_letters"][0]


def test_reconciliation_candidates_use_stable_uuid_keyset_pagination(monkeypatch):
    fake_qdrant = ModuleType("qdrant_client")
    fake_qdrant.QdrantClient = object
    fake_qdrant.models = SimpleNamespace()
    monkeypatch.setitem(sys.modules, "qdrant_client", fake_qdrant)
    sys.modules.pop("app.store", None)
    MemoryStore = importlib.import_module("app.store").MemoryStore

    class CandidateConnection:
        def __init__(self):
            self.sql = ""
            self.params = None
        def execute(self, statement, params):
            self.sql = str(statement)
            self.params = params
            return FakeMutationResult(rows=[{
                "id": "a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1",
                "device_id": "device-123", "title": "title", "body": "body",
                "updated_at": 1234, "deleted_at": None,
            }])

    connection = CandidateConnection()
    store = MemoryStore.__new__(MemoryStore)
    store.engine = FakeEngine(connection)
    cursor = "00000000-0000-0000-0000-000000000001"

    rows = store.reconciliation_candidates(17, cursor)

    assert len(rows) == 1
    assert "id > CAST(:after_id AS uuid)" in connection.sql
    assert "ORDER BY id" in connection.sql
    assert connection.params == {"limit": 17, "after_id": cursor}


def test_reconciliation_enqueue_revalidates_and_queues_upsert_and_delete(monkeypatch):
    fake_qdrant = ModuleType("qdrant_client")
    fake_qdrant.QdrantClient = object
    fake_qdrant.models = SimpleNamespace()
    monkeypatch.setitem(sys.modules, "qdrant_client", fake_qdrant)
    sys.modules.pop("app.store", None)
    MemoryStore = importlib.import_module("app.store").MemoryStore

    active_id = "a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1"
    deleted_id = "b2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a2"
    changed_id = "c2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a3"

    class ReconcileConnection:
        def __init__(self):
            self.statements = []
            self.insert_params = []
        def execute(self, statement, params):
            sql = str(statement)
            self.statements.append((sql, params))
            if sql.lstrip().startswith("SELECT id FROM knowledge_notes"):
                return FakeMutationResult(rows=[] if params["id"] == changed_id else [{"id": params["id"]}])
            if "INSERT INTO memory_outbox" in sql:
                self.insert_params.append(params)
                return FakeMutationResult(rowcount=1)
            raise AssertionError(f"Unexpected SQL: {sql}")

    connection = ReconcileConnection()
    store = MemoryStore.__new__(MemoryStore)
    store.settings = SimpleNamespace(vector_size=2)
    store.engine = FakeEngine(connection)
    store.qdrant = object()  # Reconciliation must enqueue, never write directly to Qdrant.

    result = store.enqueue_reconciliation_batch([
        {"id": active_id, "device_id": "device-123", "title": "title", "body": "body",
         "updated_at": 1234, "deleted_at": None, "vector": [0.1, 0.2]},
        {"id": deleted_id, "device_id": "device-123", "title": "old", "body": "old",
         "updated_at": 1235, "deleted_at": 1235},
        {"id": changed_id, "device_id": "device-123", "title": "changed", "body": "changed",
         "updated_at": 1236, "deleted_at": None, "vector": [0.2, 0.3]},
    ])

    assert result == {"enqueued": 2, "upserts": 1, "deletes": 1, "skipped_changed": 1}
    lock_statements = [sql for sql, _ in connection.statements if sql.lstrip().startswith("SELECT id FROM knowledge_notes")]
    assert len(lock_statements) == 3
    assert all("FOR UPDATE" in sql for sql in lock_statements)
    assert len(connection.insert_params) == 2
    assert connection.insert_params[0]["vector"] == "[0.1,0.2]"
    assert connection.insert_params[1] == {"id": deleted_id}


def test_reconciliation_enqueue_rejects_bad_vector_before_database_write(monkeypatch):
    fake_qdrant = ModuleType("qdrant_client")
    fake_qdrant.QdrantClient = object
    fake_qdrant.models = SimpleNamespace()
    monkeypatch.setitem(sys.modules, "qdrant_client", fake_qdrant)
    sys.modules.pop("app.store", None)
    MemoryStore = importlib.import_module("app.store").MemoryStore
    store = MemoryStore.__new__(MemoryStore)
    store.settings = SimpleNamespace(vector_size=3)
    store.engine = FakeEngine(FakeConnection([]))

    with pytest.raises(ValueError, match="dimension"):
        store.enqueue_reconciliation_batch([{
            "id": "a2f4d0c0-ec54-4b9f-8f3d-7f6d2d7a10a1",
            "device_id": "device-123", "title": "title", "body": "body",
            "updated_at": 1234, "deleted_at": None, "vector": [0.1, 0.2],
        }])
