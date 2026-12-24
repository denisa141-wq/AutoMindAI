from postgres_qdrant_sync import PostgresQdrantMemorySync
from automindai_memory import MemoryRecord

class Repository:
    def __init__(self,event=None,record=None):
        self.event=event; self.record=record; self.completed=[]; self.retried=[]
    def claim_next_index_event(self):
        event,self.event=self.event,None
        return event
    def get(self,memory_id): return self.record
    def complete_index_event(self,event_id): self.completed.append(event_id)
    def retry_index_event(self,event_id,delay,error): self.retried.append((event_id,delay,error))

class SemanticIndex:
    def __init__(self,fail=False):
        self.fail=fail; self.upserts=[]; self.deletes=[]
    def upsert_embedding(self,memory_id,text,metadata):
        if self.fail: raise RuntimeError("secret endpoint and user content must not leak")
        self.upserts.append((memory_id,text,metadata))
    def delete_embedding(self,memory_id):
        if self.fail: raise TimeoutError("secret endpoint")
        self.deletes.append(memory_id)

def test_sync_upsert_reads_canonical_record_and_completes():
    record=MemoryRecord.create("canonical text",category="repair",source="conversation",importance=.8,now=10)
    repo=Repository({"event_id":1,"memory_id":record.memory_id,"operation":"upsert","attempts":1},record)
    index=SemanticIndex()
    assert PostgresQdrantMemorySync(repo,index).run_once() is True
    assert index.upserts==[(record.memory_id,"canonical text",{"category":"repair","source":"conversation","importance":.8})]
    assert repo.completed==[1] and repo.retried==[]

def test_sync_delete_removes_vector_and_completes():
    repo=Repository({"event_id":2,"memory_id":"mem-2","operation":"delete","attempts":1})
    index=SemanticIndex()
    assert PostgresQdrantMemorySync(repo,index).run_once() is True
    assert index.deletes==["mem-2"] and repo.completed==[2]

def test_upsert_event_for_missing_record_reconciles_as_delete():
    repo=Repository({"event_id":3,"memory_id":"mem-3","operation":"upsert","attempts":1},None)
    index=SemanticIndex()
    assert PostgresQdrantMemorySync(repo,index).run_once() is True
    assert index.deletes==["mem-3"] and repo.completed==[3]

def test_qdrant_failure_is_retried_without_leaking_exception_text():
    repo=Repository({"event_id":4,"memory_id":"mem-4","operation":"delete","attempts":3})
    index=SemanticIndex(fail=True)
    assert PostgresQdrantMemorySync(repo,index).run_once() is True
    assert repo.completed==[]
    assert repo.retried==[(4,4,"sync_failed:TimeoutError")]
    assert "secret" not in repo.retried[0][2]

def test_empty_queue_returns_false():
    assert PostgresQdrantMemorySync(Repository(None),SemanticIndex()).run_once() is False

def test_retry_backoff_is_capped():
    repo=Repository({"event_id":5,"memory_id":"mem-5","operation":"delete","attempts":99})
    PostgresQdrantMemorySync(repo,SemanticIndex(fail=True),max_retry_seconds=30).run_once()
    assert repo.retried[0][1]==30
