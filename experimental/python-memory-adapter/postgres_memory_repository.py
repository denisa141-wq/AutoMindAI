"""PostgreSQL canonical memory repository with transactional Qdrant outbox."""
from __future__ import annotations
import json, re, time
from typing import Callable
try:
    from .automindai_memory import MemoryRecord, validate_record, _bounded_limit, _finite_number
except ImportError:
    from automindai_memory import MemoryRecord, validate_record, _bounded_limit, _finite_number

class PostgresMemoryRepository:
    def __init__(self, connection_factory: Callable[[], object]):
        if not callable(connection_factory):
            raise TypeError("connection_factory must be callable")
        self._connect = connection_factory

    @staticmethod
    def _record(row):
        if row is None:
            return None
        tags = json.loads(row[7]) if isinstance(row[7], str) else row[7]
        return validate_record(MemoryRecord(
            row[0], row[1], row[2], row[3], float(row[4]), float(row[5]),
            float(row[6]) if row[6] is not None else None, tuple(tags or ()), bool(row[8])))

    def _run(self, operation):
        conn = self._connect()
        try:
            result = operation(conn)
            conn.commit()
            return result
        except BaseException:
            try:
                conn.rollback()
            except Exception:
                pass
            raise
        finally:
            conn.close()

    def migrate(self):
        def op(conn):
            cur = conn.cursor()
            try:
                cur.execute("""CREATE TABLE IF NOT EXISTS automindai_schema_migrations (
                    version INTEGER PRIMARY KEY, applied_at TIMESTAMPTZ NOT NULL DEFAULT NOW())""")
                cur.execute("""CREATE TABLE IF NOT EXISTS automindai_memories (
                    memory_id VARCHAR(64) PRIMARY KEY, content VARCHAR(8000) NOT NULL,
                    category VARCHAR(48) NOT NULL, source VARCHAR(48) NOT NULL,
                    importance DOUBLE PRECISION NOT NULL CHECK(importance BETWEEN 0 AND 1),
                    created_at DOUBLE PRECISION NOT NULL CHECK(created_at >= 0), expires_at DOUBLE PRECISION,
                    tags JSONB NOT NULL DEFAULT '[]'::jsonb, user_approved BOOLEAN NOT NULL DEFAULT FALSE,
                    CHECK(expires_at IS NULL OR expires_at > created_at))""")
                cur.execute("CREATE INDEX IF NOT EXISTS idx_automindai_memories_expiry ON automindai_memories(expires_at)")
                cur.execute("CREATE INDEX IF NOT EXISTS idx_automindai_memories_importance_created ON automindai_memories(importance DESC,created_at DESC)")
                cur.execute("""CREATE TABLE IF NOT EXISTS automindai_memory_index_outbox (
                    event_id BIGSERIAL PRIMARY KEY, memory_id VARCHAR(64) NOT NULL,
                    operation VARCHAR(8) NOT NULL CHECK(operation IN ('upsert','delete')),
                    created_at TIMESTAMPTZ NOT NULL DEFAULT NOW(), available_at TIMESTAMPTZ NOT NULL DEFAULT NOW(),
                    locked_until TIMESTAMPTZ, attempts INTEGER NOT NULL DEFAULT 0 CHECK(attempts >= 0),
                    processed_at TIMESTAMPTZ, last_error VARCHAR(160))""")
                cur.execute("""CREATE INDEX IF NOT EXISTS idx_automindai_memory_index_outbox_pending
                    ON automindai_memory_index_outbox(available_at,event_id) WHERE processed_at IS NULL""")
                cur.execute("INSERT INTO automindai_schema_migrations(version) VALUES(1),(2) ON CONFLICT(version) DO NOTHING")
            finally:
                cur.close()
        self._run(op)

    def upsert(self, record):
        validate_record(record)
        if not record.user_approved:
            raise ValueError("Explicit user approval is required to persist a personal memory")
        def op(conn):
            cur = conn.cursor()
            try:
                cur.execute("""INSERT INTO automindai_memories
                    (memory_id,content,category,source,importance,created_at,expires_at,tags,user_approved)
                    VALUES(%s,%s,%s,%s,%s,%s,%s,%s::jsonb,%s)
                    ON CONFLICT(memory_id) DO UPDATE SET content=EXCLUDED.content,
                    category=EXCLUDED.category,source=EXCLUDED.source,importance=EXCLUDED.importance,
                    created_at=EXCLUDED.created_at,expires_at=EXCLUDED.expires_at,
                    tags=EXCLUDED.tags,user_approved=EXCLUDED.user_approved""",
                    (record.memory_id,record.content,record.category,record.source,record.importance,
                     record.created_at,record.expires_at,json.dumps(list(record.tags)),record.user_approved))
                cur.execute("INSERT INTO automindai_memory_index_outbox(memory_id,operation) VALUES(%s,'upsert')",
                            (record.memory_id,))
            finally:
                cur.close()
        self._run(op)

    def get(self, memory_id):
        def op(conn):
            cur=conn.cursor()
            try:
                cur.execute("""SELECT memory_id,content,category,source,importance,created_at,
                    expires_at,tags,user_approved FROM automindai_memories WHERE memory_id=%s""",(memory_id,))
                return self._record(cur.fetchone())
            finally:
                cur.close()
        return self._run(op)

    def delete(self, memory_id):
        if not isinstance(memory_id,str) or not re.fullmatch(r"[A-Za-z0-9_-]{1,64}",memory_id):
            raise ValueError("invalid memory id")
        def op(conn):
            cur=conn.cursor()
            try:
                cur.execute("DELETE FROM automindai_memories WHERE memory_id=%s",(memory_id,))
                deleted=cur.rowcount>0
                cur.execute("INSERT INTO automindai_memory_index_outbox(memory_id,operation) VALUES(%s,'delete')",(memory_id,))
                return deleted
            finally:
                cur.close()
        return self._run(op)

    def search_text(self, query, limit=20):
        if not isinstance(query,str) or not query.strip():
            return []
        limit=_bounded_limit(limit)
        escaped=query.strip().replace("!","!!").replace("%","!%").replace("_","!_")
        def op(conn):
            cur=conn.cursor()
            try:
                cur.execute("""SELECT memory_id,content,category,source,importance,created_at,
                    expires_at,tags,user_approved FROM automindai_memories
                    WHERE (expires_at IS NULL OR expires_at>%s) AND content ILIKE %s ESCAPE '!'
                    ORDER BY importance DESC,created_at DESC LIMIT %s""",(time.time(),f"%{escaped}%",limit))
                return [self._record(row) for row in cur.fetchall()]
            finally:
                cur.close()
        return self._run(op)

    def prune_expired(self, now=None):
        stamp=time.time() if now is None else now
        if not _finite_number(stamp) or stamp<0:
            raise ValueError("now must be a non-negative finite timestamp")
        def op(conn):
            cur=conn.cursor()
            try:
                cur.execute("DELETE FROM automindai_memories WHERE expires_at IS NOT NULL AND expires_at<=%s RETURNING memory_id",(stamp,))
                ids=[row[0] for row in cur.fetchall()]
                for memory_id in ids:
                    cur.execute("INSERT INTO automindai_memory_index_outbox(memory_id,operation) VALUES(%s,'delete')",(memory_id,))
                return len(ids)
            finally:
                cur.close()
        return self._run(op)

    def claim_next_index_event(self, lease_seconds=60):
        if isinstance(lease_seconds,bool) or not isinstance(lease_seconds,(int,float)) or not 1<=lease_seconds<=300:
            raise ValueError("lease_seconds must be between 1 and 300")
        def op(conn):
            cur=conn.cursor()
            try:
                cur.execute("""WITH candidate AS (
                    SELECT candidate_event.event_id FROM automindai_memory_index_outbox AS candidate_event
                    WHERE candidate_event.processed_at IS NULL AND candidate_event.available_at<=NOW()
                      AND (candidate_event.locked_until IS NULL OR candidate_event.locked_until<NOW())
                      AND NOT EXISTS (SELECT 1 FROM automindai_memory_index_outbox AS prior
                        WHERE prior.memory_id=candidate_event.memory_id
                          AND prior.event_id<candidate_event.event_id AND prior.processed_at IS NULL)
                    ORDER BY candidate_event.event_id FOR UPDATE SKIP LOCKED LIMIT 1)
                    UPDATE automindai_memory_index_outbox AS o
                    SET locked_until=NOW()+(%s * INTERVAL '1 second'),attempts=attempts+1
                    FROM candidate WHERE o.event_id=candidate.event_id
                    RETURNING o.event_id,o.memory_id,o.operation,o.attempts""",(float(lease_seconds),))
                row=cur.fetchone()
                return None if row is None else {"event_id":int(row[0]),"memory_id":row[1],"operation":row[2],"attempts":int(row[3])}
            finally:
                cur.close()
        return self._run(op)

    def complete_index_event(self,event_id):
        self._update_index_event("""UPDATE automindai_memory_index_outbox SET processed_at=NOW(),
            locked_until=NULL,last_error=NULL WHERE event_id=%s AND processed_at IS NULL""",(event_id,))

    def retry_index_event(self,event_id,delay_seconds,error_code):
        if isinstance(delay_seconds,bool) or not isinstance(delay_seconds,(int,float)) or not 1<=delay_seconds<=3600:
            raise ValueError("delay_seconds must be between 1 and 3600")
        if not isinstance(error_code,str) or not error_code or len(error_code)>160:
            raise ValueError("error_code must be a non-empty bounded string")
        self._update_index_event("""UPDATE automindai_memory_index_outbox
            SET available_at=NOW()+(%s * INTERVAL '1 second'),locked_until=NULL,last_error=%s
            WHERE event_id=%s AND processed_at IS NULL""",(float(delay_seconds),error_code,event_id))

    def _update_index_event(self,sql,params):
        def op(conn):
            cur=conn.cursor()
            try:
                cur.execute(sql,params)
            finally:
                cur.close()
        self._run(op)
