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
