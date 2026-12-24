"""At-least-once PostgreSQL outbox -> Qdrant index synchronizer."""
from __future__ import annotations

class PostgresQdrantMemorySync:
    def __init__(self, repository, semantic_index, *, max_retry_seconds=3600):
        required_repo=("claim_next_index_event","complete_index_event","retry_index_event","get")
        required_index=("upsert_embedding","delete_embedding")
        if any(not callable(getattr(repository,n,None)) for n in required_repo):
            raise TypeError("repository does not implement the PostgreSQL outbox contract")
        if any(not callable(getattr(semantic_index,n,None)) for n in required_index):
            raise TypeError("semantic_index does not implement the semantic index contract")
        if isinstance(max_retry_seconds,bool) or not isinstance(max_retry_seconds,int) or not 1<=max_retry_seconds<=86400:
            raise ValueError("max_retry_seconds must be between 1 and 86400")
        self._repository=repository
        self._index=semantic_index
        self._max_retry_seconds=max_retry_seconds

    def run_once(self) -> bool:
        """Process one event; a crash before ack safely replays an idempotent operation."""
        event=self._repository.claim_next_index_event()
        if event is None:
            return False
        event_id=event.get("event_id")
        memory_id=event.get("memory_id")
        operation=event.get("operation")
        attempts=event.get("attempts",1)
        try:
            if not isinstance(event_id,int) or event_id<=0:
                raise ValueError("invalid outbox event id")
            if not isinstance(memory_id,str) or not memory_id:
                raise ValueError("invalid outbox memory id")
            if operation=="delete":
                self._index.delete_embedding(memory_id)
            elif operation=="upsert":
                record=self._repository.get(memory_id)
                if record is None:
                    self._index.delete_embedding(memory_id)
                else:
                    self._index.upsert_embedding(record.memory_id,record.content,{
                        "category":record.category,"source":record.source,"importance":record.importance})
            else:
                raise ValueError("unknown outbox operation")
            self._repository.complete_index_event(event_id)
            return True
        except Exception as exc:
            # Do not persist exception text: it can contain credentials or private content.
            safe_code=f"sync_failed:{type(exc).__name__}"[:160]
            try:
                attempt=attempts if isinstance(attempts,int) and not isinstance(attempts,bool) else 1
                delay=min(self._max_retry_seconds,2**min(max(attempt-1,0),12))
                self._repository.retry_index_event(event_id,delay,safe_code)
            except Exception:
                pass  # The lease expiry recovers the event if retry bookkeeping fails.
            return True
