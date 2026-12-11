"""PostgreSQL adapter for AutoMindAI structured memory.

Uses an injected DB-API 2.0 connection factory. Importing never connects and
psycopg is an optional runtime dependency.
"""
from __future__ import annotations
import json
import time
from typing import Callable
try:
    from .automindai_memory import MemoryRecord, validate_record
except ImportError:
    from automindai_memory import MemoryRecord, validate_record


class PostgresMemoryRepository:
    """PostgreSQL implementation of StructuredMemoryRepository."""
    def __init__(self, connection_factory: Callable[[], object]):
        if not callable(connection_factory):
            raise TypeError("connection_factory must be callable")
        self._connect = connection_factory

    @staticmethod
    def _record(row):
        if row is None:
            return None
        tags = row[7]
        if isinstance(tags, str):
            tags = json.loads(tags)
        return MemoryRecord(row[0], row[1], row[2], row[3], float(row[4]),
                            float(row[5]), float(row[6]) if row[6] is not None else None,
                            tuple(tags or ()), bool(row[8]))

    def _run(self, operation):
        conn = self._connect()
        try:
            result = operation(conn)
            conn.commit()
            return result
        except Exception:
            conn.rollback()
            raise
        finally:
            conn.close()

    def migrate(self):
        def op(conn):
            cur = conn.cursor()
            cur.execute("""CREATE TABLE IF NOT EXISTS automindai_schema_migrations (
                version INTEGER PRIMARY KEY, applied_at TIMESTAMPTZ NOT NULL DEFAULT NOW())""")
            cur.execute("""CREATE TABLE IF NOT EXISTS automindai_memories (
                memory_id VARCHAR(64) PRIMARY KEY, content VARCHAR(8000) NOT NULL,
                category VARCHAR(48) NOT NULL, source VARCHAR(48) NOT NULL,
                importance DOUBLE PRECISION NOT NULL CHECK (importance BETWEEN 0 AND 1),
                created_at DOUBLE PRECISION NOT NULL CHECK (created_at >= 0),
                expires_at DOUBLE PRECISION NULL, tags JSONB NOT NULL DEFAULT '[]'::jsonb,
                user_approved BOOLEAN NOT NULL DEFAULT FALSE,
                CHECK (expires_at IS NULL OR expires_at > created_at))""")
            cur.execute("CREATE INDEX IF NOT EXISTS idx_automindai_memories_expiry ON automindai_memories(expires_at)")
            cur.execute("CREATE INDEX IF NOT EXISTS idx_automindai_memories_importance_created ON automindai_memories(importance DESC, created_at DESC)")
            cur.execute("INSERT INTO automindai_schema_migrations(version) VALUES (1) ON CONFLICT (version) DO NOTHING")
            cur.close()
        self._run(op)

    def upsert(self, record: MemoryRecord):
        validate_record(record)
        def op(conn):
            cur = conn.cursor()
            cur.execute("""INSERT INTO automindai_memories
                (memory_id,content,category,source,importance,created_at,expires_at,tags,user_approved)
                VALUES (%s,%s,%s,%s,%s,%s,%s,%s::jsonb,%s)
                ON CONFLICT(memory_id) DO UPDATE SET content=EXCLUDED.content,
                category=EXCLUDED.category,source=EXCLUDED.source,importance=EXCLUDED.importance,
                created_at=EXCLUDED.created_at,expires_at=EXCLUDED.expires_at,
                tags=EXCLUDED.tags,user_approved=EXCLUDED.user_approved""",
                (record.memory_id, record.content, record.category, record.source,
                 record.importance, record.created_at, record.expires_at,
                 json.dumps(list(record.tags)), record.user_approved))
            cur.close()
        self._run(op)

    def get(self, memory_id: str):
        def op(conn):
            cur = conn.cursor()
            cur.execute("""SELECT memory_id,content,category,source,importance,created_at,
                expires_at,tags,user_approved FROM automindai_memories WHERE memory_id=%s""", (memory_id,))
            row = cur.fetchone(); cur.close()
            return self._record(row)
        return self._run(op)

    def delete(self, memory_id: str) -> bool:
        def op(conn):
            cur = conn.cursor(); cur.execute("DELETE FROM automindai_memories WHERE memory_id=%s", (memory_id,))
            changed = cur.rowcount > 0; cur.close(); return changed
        return self._run(op)

    def search_text(self, query: str, limit: int = 20):
        if not isinstance(query, str) or not query.strip():
            return []
        limit = max(1, min(int(limit), 100))
        escaped = query.strip().replace("\\", "\\\\").replace("%", "\\%").replace("_", "\\_")
        def op(conn):
            cur = conn.cursor()
            cur.execute("""SELECT memory_id,content,category,source,importance,created_at,
                expires_at,tags,user_approved FROM automindai_memories
                WHERE (expires_at IS NULL OR expires_at > %s) AND content ILIKE %s ESCAPE '\\'
                ORDER BY importance DESC,created_at DESC LIMIT %s""", (time.time(), f"%{escaped}%", limit))
            rows = cur.fetchall(); cur.close()
            return [self._record(row) for row in rows]
        return self._run(op)

    def prune_expired(self, now: float | None = None) -> int:
        stamp = time.time() if now is None else now
        def op(conn):
            cur = conn.cursor(); cur.execute("DELETE FROM automindai_memories WHERE expires_at IS NOT NULL AND expires_at <= %s", (stamp,))
            count = cur.rowcount; cur.close(); return count
        return self._run(op)
