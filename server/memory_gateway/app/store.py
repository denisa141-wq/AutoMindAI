from __future__ import annotations

import json
import logging
import math
import uuid

from sqlalchemy import create_engine, text
from qdrant_client import QdrantClient, models

logger = logging.getLogger(__name__)

# After this many failed deliveries, quarantine the event rather than letting
# one permanently broken vector block newer operations for the same note.
OUTBOX_MAX_ATTEMPTS = 12


class MemoryStore:
    def __init__(self, settings):
        self.settings = settings
        self.engine = create_engine(settings.postgres_url, pool_pre_ping=True, pool_size=5, max_overflow=5)
        self.qdrant = QdrantClient(url=settings.qdrant_url, timeout=5.0)

    def initialize(self):
        with self.engine.begin() as conn:
            conn.execute(text("""
                CREATE TABLE IF NOT EXISTS knowledge_notes (
                    id UUID PRIMARY KEY,
                    device_id VARCHAR(128) NOT NULL,
                    title VARCHAR(120) NOT NULL,
                    body TEXT NOT NULL,
                    updated_at BIGINT NOT NULL,
                    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
                    deleted_at BIGINT NULL
                )
            """))
            # Safe upgrade for installations created before tombstones existed.
            conn.execute(text(
                "ALTER TABLE knowledge_notes ADD COLUMN IF NOT EXISTS deleted_at BIGINT NULL"
            ))
            conn.execute(text("CREATE INDEX IF NOT EXISTS knowledge_notes_updated_idx ON knowledge_notes(updated_at DESC)"))
            conn.execute(text("CREATE INDEX IF NOT EXISTS knowledge_notes_active_idx ON knowledge_notes(id) WHERE deleted_at IS NULL"))
            conn.execute(text("""
                CREATE TABLE IF NOT EXISTS memory_outbox (
                    event_id BIGSERIAL PRIMARY KEY,
                    note_id UUID NOT NULL,
                    operation VARCHAR(16) NOT NULL CHECK (operation IN ('upsert', 'delete')),
                    vector JSONB NULL,
                    payload JSONB NULL,
                    attempts INTEGER NOT NULL DEFAULT 0,
                    last_error VARCHAR(120) NULL,
                    next_attempt_at TIMESTAMPTZ NOT NULL DEFAULT now(),
                    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
                    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),
                    processed_at TIMESTAMPTZ NULL
                )
            """))
            conn.execute(text(
                "ALTER TABLE memory_outbox ADD COLUMN IF NOT EXISTS next_attempt_at TIMESTAMPTZ NOT NULL DEFAULT now()"
            ))
            # Quarantine only after bounded retries. Dead-letter rows are retained
            # for operator diagnosis and are excluded from delivery ordering.
            conn.execute(text(
                "ALTER TABLE memory_outbox ADD COLUMN IF NOT EXISTS dead_lettered_at TIMESTAMPTZ NULL"
            ))
            conn.execute(text(
                "ALTER TABLE memory_outbox ADD COLUMN IF NOT EXISTS dead_letter_reason VARCHAR(120) NULL"
            ))
            # Bound table growth without touching pending/retrying operations.
            conn.execute(text(
                "DELETE FROM memory_outbox WHERE processed_at < now() - interval '30 days'"
            ))
            conn.execute(text("""
                CREATE INDEX IF NOT EXISTS memory_outbox_pending_idx
                ON memory_outbox(next_attempt_at, event_id) WHERE processed_at IS NULL
            """))
            # Keep the Stage24 index in place for rollback compatibility; add
            # a narrower index for the new active-event ordering predicate.
            conn.execute(text("""
                CREATE INDEX IF NOT EXISTS memory_outbox_note_active_order_idx
                ON memory_outbox(note_id, event_id)
                WHERE processed_at IS NULL AND dead_lettered_at IS NULL
            """))
            conn.execute(text("""
                CREATE INDEX IF NOT EXISTS memory_outbox_dead_letter_idx
                ON memory_outbox(dead_lettered_at DESC, event_id DESC)
                WHERE processed_at IS NULL AND dead_lettered_at IS NOT NULL
            """))
        if not self.qdrant.collection_exists(self.settings.qdrant_collection):
            self.qdrant.create_collection(
                collection_name=self.settings.qdrant_collection,
                vectors_config=models.VectorParams(size=self.settings.vector_size, distance=models.Distance.COSINE)
            )

    def _validated_vector(self, vector):
        try:
            values = [float(value) for value in vector]
        except (TypeError, ValueError) as exc:
            raise ValueError("Embedding vector must contain numeric values") from exc
        if len(values) != self.settings.vector_size:
            raise ValueError(
                f"Embedding dimension {len(values)} != configured {self.settings.vector_size}"
            )
        if not all(math.isfinite(value) for value in values):
            raise ValueError("Embedding vector must contain only finite values")
        return values

    def upsert(self, note_id, device_id, title, body, updated_at, vector):
        vector = self._validated_vector(vector)
        payload = {
            "device_id": device_id,
            "title": title,
            "body": body,
            "updated_at": updated_at,
        }
        # The note and its Qdrant delivery event commit atomically in PostgreSQL.
        # Qdrant is updated asynchronously by process_outbox(); retries are safe
        # because upsert is idempotent for a stable point id and latest payload.
        with self.engine.begin() as conn:
            result = conn.execute(text("""
                INSERT INTO knowledge_notes(id,device_id,title,body,updated_at,deleted_at)
                VALUES (:id,:device,:title,:body,:updated,NULL)
                ON CONFLICT(id) DO UPDATE SET device_id=EXCLUDED.device_id,
                    title=EXCLUDED.title, body=EXCLUDED.body,
                    updated_at=EXCLUDED.updated_at, deleted_at=NULL
                WHERE knowledge_notes.device_id = EXCLUDED.device_id
                  AND knowledge_notes.updated_at <= EXCLUDED.updated_at
                  AND (knowledge_notes.deleted_at IS NULL
                       OR knowledge_notes.deleted_at < EXCLUDED.updated_at)
            """), {"id":note_id,"device":device_id,"title":title,"body":body,"updated":updated_at})
            accepted = result.rowcount == 1
            if accepted:
                conn.execute(text("""
                    INSERT INTO memory_outbox(note_id, operation, vector, payload)
                    VALUES (:id, 'upsert', CAST(:vector AS jsonb), CAST(:payload AS jsonb))
                """), {
                    "id": note_id,
                    "vector": json.dumps(vector, separators=(",", ":")),
                    "payload": json.dumps(payload, ensure_ascii=False),
                })
        # Best-effort low-latency delivery. A failure is retained in the outbox
        # and the background worker retries it; durable acceptance is PostgreSQL.
        try:
            self.process_outbox(limit=16)
        except Exception:
            # The note and outbox event are already committed. Do not report a
            # false write failure; the background worker will retry delivery.
            logger.exception("Immediate memory outbox delivery failed after upsert")
        return accepted

    def delete(self, note_id, device_id, deleted_at):
        # The tombstone and delete event commit together. Search always filters
        # through PostgreSQL, so pending Qdrant deletion cannot resurrect text.
        with self.engine.begin() as conn:
            result = conn.execute(text("""
                UPDATE knowledge_notes
                SET deleted_at=:deleted, updated_at=GREATEST(updated_at, :deleted)
                WHERE id=:id AND device_id=:device
                  AND (deleted_at IS NULL OR deleted_at <= :deleted)
            """), {"id":note_id, "device":device_id, "deleted":deleted_at})
            changed = result.rowcount == 1
            if changed:
                conn.execute(text("""
                    INSERT INTO memory_outbox(note_id, operation, vector, payload)
                    VALUES (:id, 'delete', NULL, NULL)
                """), {"id": note_id})
        try:
            self.process_outbox(limit=16)
        except Exception:
            logger.exception("Immediate memory outbox delivery failed after delete")
        return changed

    def process_outbox(self, limit=32):
        """Deliver pending Qdrant mutations in per-note order, retrying failures.

        A crash after a successful Qdrant operation but before the PostgreSQL
        commit replays the event. Qdrant upsert/delete are idempotent, making
        this an at-least-once delivery mechanism rather than a distributed
        exactly-once transaction.
        """
        if not isinstance(limit, int) or limit < 1 or limit > 256:
            raise ValueError("Outbox batch size must be between 1 and 256")
        delivered = 0
        failed = 0
        dead_lettered = 0
        with self.engine.begin() as conn:
            events = conn.execute(text("""
                SELECT event_id, note_id, operation, vector, payload, attempts
                FROM memory_outbox AS current
                WHERE current.processed_at IS NULL
                  AND current.dead_lettered_at IS NULL
                  AND current.next_attempt_at <= now()
                  AND NOT EXISTS (
                    SELECT 1 FROM memory_outbox AS older
                    WHERE older.note_id = current.note_id
                      AND older.event_id < current.event_id
                      AND older.processed_at IS NULL
                      AND older.dead_lettered_at IS NULL
                  )
                ORDER BY current.event_id
                LIMIT :limit
                FOR UPDATE OF current SKIP LOCKED
            """), {"limit": limit}).mappings().all()

            for event in events:
                try:
                    if event["operation"] == "upsert":
                        self.qdrant.upsert(
                            collection_name=self.settings.qdrant_collection,
                            points=[models.PointStruct(
                                id=str(event["note_id"]),
                                vector=event["vector"],
                                payload=event["payload"],
                            )],
                        )
                    elif event["operation"] == "delete":
                        self.qdrant.delete(
                            collection_name=self.settings.qdrant_collection,
                            points_selector=models.PointIdsList(
                                points=[str(event["note_id"])]
                            ),
                        )
                    else:
                        raise ValueError("Unknown memory outbox operation")
                except Exception as exc:
                    conn.execute(text("""
                        UPDATE memory_outbox
                        SET attempts = attempts + 1,
                            last_error = :error,
                            dead_lettered_at = CASE
                                WHEN attempts + 1 >= :max_attempts THEN now()
                                ELSE NULL
                            END,
                            dead_letter_reason = CASE
                                WHEN attempts + 1 >= :max_attempts THEN :error
                                ELSE NULL
                            END,
                            next_attempt_at = now() + make_interval(
                                secs => LEAST(300, power(2, LEAST(attempts + 1, 8))::int)
                            ),
                            updated_at = now()
                        WHERE event_id = :event_id
                    """), {
                        "event_id": event["event_id"],
                        "error": type(exc).__name__[:120],
                        "max_attempts": OUTBOX_MAX_ATTEMPTS,
                    })
                    failed += 1
                    if event.get("attempts", 0) + 1 >= OUTBOX_MAX_ATTEMPTS:
                        dead_lettered += 1
                else:
                    conn.execute(text("""
                        UPDATE memory_outbox
                        SET processed_at = now(), last_error = NULL,
                            updated_at = now()
                        WHERE event_id = :event_id
                    """), {"event_id": event["event_id"]})
                    delivered += 1
        return {"delivered": delivered, "failed": failed,
                "dead_lettered": dead_lettered}

    def reconciliation_candidates(self, limit=17, after_id=None):
        """Read a bounded UUID-ordered page of canonical PostgreSQL note state."""
        if not isinstance(limit, int) or not 1 <= limit <= 65:
            raise ValueError("Reconciliation page size must be between 1 and 65")
        params = {"limit": limit}
        if after_id is None:
            statement = text("""
                SELECT id::text AS id, device_id, title, body, updated_at, deleted_at
                FROM knowledge_notes
                ORDER BY id
                LIMIT :limit
            """)
        else:
            try:
                cursor = str(uuid.UUID(str(after_id)))
            except (TypeError, ValueError, AttributeError) as exc:
                raise ValueError("Reconciliation cursor must be a UUID") from exc
            params["after_id"] = cursor
            statement = text("""
                SELECT id::text AS id, device_id, title, body, updated_at, deleted_at
                FROM knowledge_notes
                WHERE id > CAST(:after_id AS uuid)
                ORDER BY id
                LIMIT :limit
            """)
        with self.engine.begin() as conn:
            rows = conn.execute(statement, params).mappings().all()
        return [dict(row) for row in rows]

    def enqueue_reconciliation_batch(self, items):
        """Append fresh canonical repairs through the ordered durable outbox.

        Each note row is locked and revalidated before appending. If the note
        changed after the page was read or while its embedding was computed,
        the stale repair is skipped. Existing pending events are deliberately
        not coalesced: the new event must remain behind them, so a preceding
        event that later dead-letters cannot prevent this repair from running.
        """
        if not isinstance(items, list) or len(items) > 64:
            raise ValueError("Reconciliation batch must contain at most 64 items")
        if not items:
            return {"enqueued": 0, "upserts": 0, "deletes": 0, "skipped_changed": 0}

        upserts = 0
        deletes = 0
        skipped_changed = 0
        with self.engine.begin() as conn:
            for item in items:
                try:
                    note_id = str(uuid.UUID(str(item["id"])))
                except (KeyError, TypeError, ValueError, AttributeError) as exc:
                    raise ValueError("Reconciliation item id must be a UUID") from exc

                if item.get("deleted_at") is None:
                    vector = self._validated_vector(item.get("vector", []))
                    title = item["title"]
                    body = item["body"]
                    device_id = item["device_id"]
                    updated_at = item["updated_at"]
                    locked = conn.execute(text("""
                        SELECT id FROM knowledge_notes
                        WHERE id = CAST(:id AS uuid)
                          AND device_id = :device_id
                          AND title = :title
                          AND body = :body
                          AND updated_at = :updated_at
                          AND deleted_at IS NULL
                        FOR UPDATE
                    """), {
                        "id": note_id, "device_id": device_id, "title": title,
                        "body": body, "updated_at": updated_at,
                    }).first()
                    if locked is None:
                        skipped_changed += 1
                        continue
                    payload = {
                        "device_id": device_id,
                        "title": title,
                        "body": body,
                        "updated_at": updated_at,
                    }
                    conn.execute(text("""
                        INSERT INTO memory_outbox(note_id, operation, vector, payload)
                        VALUES (CAST(:id AS uuid), 'upsert',
                                CAST(:vector AS jsonb), CAST(:payload AS jsonb))
                    """), {
                        "id": note_id,
                        "vector": json.dumps(vector, separators=(",", ":")),
                        "payload": json.dumps(payload, ensure_ascii=False),
                    })
                    upserts += 1
                else:
                    updated_at = item["updated_at"]
                    deleted_at = item["deleted_at"]
                    locked = conn.execute(text("""
                        SELECT id FROM knowledge_notes
                        WHERE id = CAST(:id AS uuid)
                          AND updated_at = :updated_at
                          AND deleted_at = :deleted_at
                        FOR UPDATE
                    """), {
                        "id": note_id, "updated_at": updated_at,
                        "deleted_at": deleted_at,
                    }).first()
                    if locked is None:
                        skipped_changed += 1
                        continue
                    conn.execute(text("""
                        INSERT INTO memory_outbox(note_id, operation, vector, payload)
                        VALUES (CAST(:id AS uuid), 'delete', NULL, NULL)
                    """), {"id": note_id})
                    deletes += 1

        return {
            "enqueued": upserts + deletes,
            "upserts": upserts,
            "deletes": deletes,
            "skipped_changed": skipped_changed,
        }

    def outbox_status(self, dead_letter_limit=10):
        """Return bounded operational diagnostics without exposing note content."""
        if not isinstance(dead_letter_limit, int) or not 1 <= dead_letter_limit <= 50:
            raise ValueError("Dead-letter limit must be between 1 and 50")
        with self.engine.begin() as conn:
            summary = conn.execute(text("""
                SELECT
                    COUNT(*) FILTER (
                        WHERE processed_at IS NULL AND dead_lettered_at IS NULL
                    )::int AS pending_count,
                    COUNT(*) FILTER (
                        WHERE processed_at IS NULL AND dead_lettered_at IS NOT NULL
                    )::int AS dead_lettered_count,
                    COUNT(*) FILTER (WHERE processed_at IS NOT NULL)::int AS processed_count,
                    COALESCE(EXTRACT(EPOCH FROM (
                        now() - MIN(created_at) FILTER (
                            WHERE processed_at IS NULL AND dead_lettered_at IS NULL
                        )
                    ))::bigint, 0) AS oldest_pending_age_seconds,
                    COALESCE(MAX(attempts) FILTER (
                        WHERE processed_at IS NULL AND dead_lettered_at IS NULL
                    ), 0)::int AS max_pending_attempts
                FROM memory_outbox
            """)).mappings().all()
            dead_letters = conn.execute(text("""
                SELECT event_id, note_id::text AS note_id, operation, attempts,
                       COALESCE(dead_letter_reason, last_error) AS reason,
                       dead_lettered_at::text AS dead_lettered_at
                FROM memory_outbox
                WHERE processed_at IS NULL AND dead_lettered_at IS NOT NULL
                ORDER BY dead_lettered_at DESC, event_id DESC
                LIMIT :limit
            """), {"limit": dead_letter_limit}).mappings().all()

        row = summary[0] if summary else {}
        return {
            "pending_count": int(row.get("pending_count", 0)),
            "dead_lettered_count": int(row.get("dead_lettered_count", 0)),
            "processed_count": int(row.get("processed_count", 0)),
            "oldest_pending_age_seconds": int(row.get("oldest_pending_age_seconds", 0)),
            "max_pending_attempts": int(row.get("max_pending_attempts", 0)),
            "dead_letters": [dict(item) for item in dead_letters],
        }

    def search(self, vector, limit):
        if not isinstance(limit, int) or limit < 1 or limit > 20:
            raise ValueError("Search limit must be between 1 and 20")
        vector = self._validated_vector(vector)
        hits = self.qdrant.query_points(
            collection_name=self.settings.qdrant_collection,
            query=vector, limit=min(limit * 3, 60), with_payload=False
        ).points
        if not hits:
            return []
        ids = [str(hit.id) for hit in hits]
        # PostgreSQL is the source of truth: a failed Qdrant write must not
        # expose deleted or outdated note text.
        with self.engine.begin() as conn:
            rows = conn.execute(text("""
                SELECT id, title, body, device_id, updated_at FROM knowledge_notes
                WHERE id = ANY(CAST(:ids AS uuid[])) AND deleted_at IS NULL
            """), {"ids": ids}).mappings().all()
        active = {str(row["id"]): row for row in rows}
        results = []
        for hit in hits:
            row = active.get(str(hit.id))
            if row is not None:
                results.append({"id": str(hit.id), "score": float(hit.score),
                                "title": row["title"], "body": row["body"],
                                "device_id": row["device_id"], "updated_at": row["updated_at"]})
        return results[:limit]

    def close(self):
        self.engine.dispose()
        self.qdrant.close()
