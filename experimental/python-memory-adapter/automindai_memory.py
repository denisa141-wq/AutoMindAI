"""AutoMindAI memory domain core and deterministic SQLite development adapter."""
from __future__ import annotations
import json, math, re, sqlite3, time, uuid
from dataclasses import dataclass
from typing import Protocol, Sequence

class MemoryValidationError(ValueError):
    pass

@dataclass(frozen=True)
class MemoryRecord:
    memory_id: str
    content: str
    category: str = "general"
    source: str = "conversation"
    importance: float = 0.5
    created_at: float = 0.0
    expires_at: float | None = None
    tags: tuple[str, ...] = ()
    user_approved: bool = False

    @classmethod
    def create(cls, content: str, *, category: str = "general", source: str = "conversation",
               importance: float = 0.5, ttl_seconds: float | None = None,
               tags: Sequence[str] = (), user_approved: bool = False,
               now: float | None = None) -> "MemoryRecord":
        stamp = time.time() if now is None else now
        if ttl_seconds is not None and (not _finite_number(ttl_seconds) or ttl_seconds <= 0):
            raise MemoryValidationError("ttl_seconds must be a positive finite number")
        record = cls(str(uuid.uuid4()), content, category, source, importance, stamp,
                     stamp + ttl_seconds if ttl_seconds is not None else None,
                     tuple(tags) if isinstance(tags, (list, tuple)) else tags, user_approved)
        return validate_record(record)

def _finite_number(value) -> bool:
    return isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value)

def validate_record(record: MemoryRecord) -> MemoryRecord:
    if not isinstance(record, MemoryRecord): raise MemoryValidationError("record must be a MemoryRecord")
    if not isinstance(record.content, str) or not record.content.strip(): raise MemoryValidationError("Memory content must not be empty")
    if len(record.content) > 8000: raise MemoryValidationError("Memory content exceeds 8000 characters")
    for field, value in (("category", record.category), ("source", record.source)):
        if not isinstance(value, str) or not re.fullmatch(r"[a-z0-9_-]{1,48}", value): raise MemoryValidationError(f"Invalid memory {field}")
    if not _finite_number(record.importance) or not 0.0 <= record.importance <= 1.0: raise MemoryValidationError("Importance must be a finite number between 0 and 1")
    if not _finite_number(record.created_at) or record.created_at < 0: raise MemoryValidationError("Invalid memory creation timestamp")
    if record.expires_at is not None and (not _finite_number(record.expires_at) or record.expires_at <= record.created_at): raise MemoryValidationError("Invalid memory expiry timestamp")
    if not isinstance(record.tags, (tuple, list)) or len(record.tags) > 32 or any(not isinstance(t, str) or not re.fullmatch(r"[a-zA-Z0-9_-]{1,32}", t) for t in record.tags): raise MemoryValidationError("Invalid memory tags")
    if not isinstance(record.memory_id, str) or not re.fullmatch(r"[A-Za-z0-9_-]{1,64}", record.memory_id): raise MemoryValidationError("Invalid memory id")
    if not isinstance(record.user_approved, bool): raise MemoryValidationError("user_approved must be boolean")
    return record

class StructuredMemoryRepository(Protocol):
    def upsert(self, record: MemoryRecord) -> None: ...
    def get(self, memory_id: str) -> MemoryRecord | None: ...
    def delete(self, memory_id: str) -> bool: ...
    def search_text(self, query: str, limit: int = 20) -> list[MemoryRecord]: ...
    def prune_expired(self, now: float | None = None) -> int: ...

class SemanticMemoryIndex(Protocol):
    def upsert_embedding(self, memory_id: str, text: str, metadata: dict) -> None: ...
    def search_embedding(self, vector: Sequence[float], limit: int = 10) -> list[str]: ...
    def delete_embedding(self, memory_id: str) -> None: ...

class SQLiteMemoryRepository:
    """Offline/test adapter; not production persistence."""
    def __init__(self, path: str = ":memory:"):
        self._db = sqlite3.connect(path)
        self._db.execute("PRAGMA foreign_keys=ON")
        self._db.execute("""CREATE TABLE IF NOT EXISTS memories (
            memory_id TEXT PRIMARY KEY, content TEXT NOT NULL, category TEXT NOT NULL,
            source TEXT NOT NULL, importance REAL NOT NULL, created_at REAL NOT NULL,
            expires_at REAL, tags_json TEXT NOT NULL, user_approved INTEGER NOT NULL)""")
        self._db.commit()
    def upsert(self, record):
        validate_record(record)
        if not record.user_approved:
            raise MemoryValidationError("Explicit user approval is required to persist a personal memory")
        self._db.execute("""INSERT INTO memories VALUES(?,?,?,?,?,?,?,?,?) ON CONFLICT(memory_id) DO UPDATE SET
            content=excluded.content,category=excluded.category,source=excluded.source,importance=excluded.importance,
            created_at=excluded.created_at,expires_at=excluded.expires_at,tags_json=excluded.tags_json,user_approved=excluded.user_approved""",
            (record.memory_id,record.content,record.category,record.source,record.importance,record.created_at,record.expires_at,json.dumps(list(record.tags)),int(record.user_approved)))
        self._db.commit()
    @staticmethod
    def _decode(row): return MemoryRecord(row[0],row[1],row[2],row[3],row[4],row[5],row[6],tuple(json.loads(row[7])),bool(row[8]))
    def get(self, memory_id):
        row=self._db.execute("SELECT * FROM memories WHERE memory_id=?",(memory_id,)).fetchone(); return self._decode(row) if row else None
    def delete(self, memory_id):
        cur=self._db.execute("DELETE FROM memories WHERE memory_id=?",(memory_id,)); self._db.commit(); return cur.rowcount>0
    def search_text(self, query, limit=20):
        if not isinstance(query,str) or not query.strip(): return []
        limit=_bounded_limit(limit)
        rows=self._db.execute("SELECT * FROM memories WHERE expires_at IS NULL OR expires_at>?",(time.time(),)).fetchall()
        terms=[t.casefold() for t in re.findall(r"\w+",query)]
        scored=[]
        for row in rows:
            rec=self._decode(row); hay=(rec.content+" "+" ".join(rec.tags)).casefold(); score=sum(hay.count(t) for t in terms)
            if score: scored.append((score,rec.importance,rec.created_at,rec))
        scored.sort(key=lambda x:(x[0],x[1],x[2]),reverse=True); return [x[3] for x in scored[:limit]]
    def prune_expired(self, now=None):
        stamp=time.time() if now is None else now
        if not _finite_number(stamp) or stamp<0: raise ValueError("now must be a non-negative finite timestamp")
        cur=self._db.execute("DELETE FROM memories WHERE expires_at IS NOT NULL AND expires_at<=?",(stamp,)); self._db.commit(); return cur.rowcount
    def close(self): self._db.close()

def _bounded_limit(limit):
    if isinstance(limit,bool): raise ValueError("limit must be an integer")
    try: value=int(limit)
    except (TypeError,ValueError,OverflowError) as exc: raise ValueError("limit must be an integer") from exc
    if value != limit: raise ValueError("limit must be an integer")
    return max(1,min(value,100))
