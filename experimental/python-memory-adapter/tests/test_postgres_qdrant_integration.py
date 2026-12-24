"""Real PostgreSQL + Qdrant smoke test; enabled in GitHub Actions services."""
import os
import time
import urllib.request
import uuid
import pytest
from automindai_memory import MemoryRecord
from postgres_memory_repository import PostgresMemoryRepository
from postgres_qdrant_sync import PostgresQdrantMemorySync
from qdrant_memory_index import QdrantMemoryIndex

DSN=os.getenv("AUTOMINDAI_TEST_POSTGRES_DSN")
QDRANT=os.getenv("AUTOMINDAI_TEST_QDRANT_URL")
pytestmark=pytest.mark.skipif(not DSN or not QDRANT,reason="PostgreSQL/Qdrant service URLs are not configured")

def _wait_for_qdrant():
    deadline=time.monotonic()+45
    last_error=None
    while time.monotonic()<deadline:
        try:
            with urllib.request.urlopen(QDRANT.rstrip("/")+"/healthz",timeout=2) as response:
                if response.status==200: return
        except Exception as exc:
            last_error=exc
        time.sleep(.5)
    raise RuntimeError(f"Qdrant did not become ready: {type(last_error).__name__}")

def test_postgres_outbox_drives_real_qdrant_upsert_and_delete():
    import psycopg
    _wait_for_qdrant()
    repository=PostgresMemoryRepository(lambda: psycopg.connect(DSN))
    repository.migrate()
    collection="automindai-ci-"+uuid.uuid4().hex[:16]
    index=QdrantMemoryIndex(QDRANT,collection,3,lambda text:[0.1,0.2,0.3],provider_id="ci-embedding-v1")
    index.ensure_collection()
    sync=PostgresQdrantMemorySync(repository,index)
    record=MemoryRecord.create("integration test memory",category="ci",source="test",importance=.7,user_approved=True)
    try:
        repository.upsert(record)
        assert sync.run_once() is True
        assert record.memory_id in index.search_embedding([0.1,0.2,0.3],10)
        assert repository.delete(record.memory_id) is True
        assert sync.run_once() is True
        assert record.memory_id not in index.search_embedding([0.1,0.2,0.3],10)
    finally:
        request=urllib.request.Request(QDRANT.rstrip("/")+"/collections/"+collection,method="DELETE")
        try:
            with urllib.request.urlopen(request,timeout=5): pass
        except Exception:
            pass


def test_postgres_outbox_preserves_per_memory_order_under_parallel_claims():
    import psycopg
    repository_a=PostgresMemoryRepository(lambda: psycopg.connect(DSN))
    repository_b=PostgresMemoryRepository(lambda: psycopg.connect(DSN))
    repository_a.migrate()
    first=MemoryRecord.create("ordered first",category="ci",source="test",importance=.5,user_approved=True)
    second=MemoryRecord.create("independent second",category="ci",source="test",importance=.5,user_approved=True)
    repository_a.upsert(first)
    repository_a.delete(first.memory_id)
    repository_a.upsert(second)
    claim_a=repository_a.claim_next_index_event()
    claim_b=repository_b.claim_next_index_event()
    assert claim_a["memory_id"]==first.memory_id and claim_a["operation"]=="upsert"
    assert claim_b["memory_id"]==second.memory_id and claim_b["operation"]=="upsert"
    repository_b.complete_index_event(claim_b["event_id"])
    assert repository_b.claim_next_index_event() is None
    repository_a.complete_index_event(claim_a["event_id"])
    final_a=repository_b.claim_next_index_event()
    assert final_a["memory_id"]==first.memory_id and final_a["operation"]=="delete"
    repository_b.complete_index_event(final_a["event_id"])
