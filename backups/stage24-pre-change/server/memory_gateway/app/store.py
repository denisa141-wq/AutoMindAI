from __future__ import annotations

import math

from sqlalchemy import create_engine, text
from qdrant_client import QdrantClient, models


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
        # Keep the Qdrant mutation inside the PostgreSQL transaction while its
        # row lock is held. This prevents two concurrent updates to one note
        # from committing Qdrant writes in the reverse order of DB versions.
        # If Qdrant fails, PostgreSQL rolls back the corresponding note change.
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
                self.qdrant.upsert(
                    collection_name=self.settings.qdrant_collection,
                    points=[models.PointStruct(id=note_id, vector=vector,
                        payload={"device_id":device_id,"title":title,"body":body,"updated_at":updated_at})]
                )
        return accepted

    def delete(self, note_id, device_id, deleted_at):
        # Keep a durable tombstone. Search filters against PostgreSQL, so a failed
        # Qdrant delete cannot make the deleted note visible again.
        with self.engine.begin() as conn:
            result = conn.execute(text("""
                UPDATE knowledge_notes
                SET deleted_at=:deleted, updated_at=GREATEST(updated_at, :deleted)
                WHERE id=:id AND device_id=:device
                  AND (deleted_at IS NULL OR deleted_at <= :deleted)
            """), {"id":note_id, "device":device_id, "deleted":deleted_at})
            changed = result.rowcount == 1
            if changed:
                self.qdrant.delete(
                    collection_name=self.settings.qdrant_collection,
                    points_selector=models.PointIdsList(points=[note_id])
                )
        return changed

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
