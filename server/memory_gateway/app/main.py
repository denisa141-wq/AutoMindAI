from __future__ import annotations

import asyncio
import logging
import secrets
import time
import uuid
from contextlib import asynccontextmanager

from fastapi import FastAPI, Header, HTTPException
from pydantic import BaseModel, Field

from .config import settings
from .embeddings import EmbeddingEngine
from .store import MemoryStore

store = MemoryStore(settings)
logger = logging.getLogger(__name__)
embedder = EmbeddingEngine(settings.embedding_model, settings.vector_size,
                            local_files_only=settings.embedding_local_files_only)

async def _outbox_worker():
    # The durable outbox survives restarts; this loop provides bounded retries
    # without blocking FastAPI's event loop or request handlers.
    while True:
        try:
            result = await asyncio.to_thread(store.process_outbox, 32)
            if result["failed"]:
                logger.warning("Memory outbox delivery failures: %s", result["failed"])
            if result.get("dead_lettered"):
                logger.error("Memory outbox events quarantined: %s", result["dead_lettered"])
        except asyncio.CancelledError:
            raise
        except Exception:
            logger.exception("Memory outbox worker iteration failed")
        await asyncio.sleep(2.0)


@asynccontextmanager
async def lifespan(_: FastAPI):
    store.initialize()
    worker = asyncio.create_task(_outbox_worker())
    try:
        yield
    finally:
        worker.cancel()
        try:
            await worker
        except asyncio.CancelledError:
            pass
        store.close()

app = FastAPI(title="AutoMindAI Memory Gateway", version="0.4.0", lifespan=lifespan)

class NoteIn(BaseModel):
    id: str
    device_id: str = Field(min_length=8, max_length=128)
    title: str = Field(min_length=1, max_length=120)
    body: str = Field(min_length=1, max_length=settings.max_body_chars)
    updated_at: int = Field(gt=0)

class NoteDeleteIn(BaseModel):
    device_id: str = Field(min_length=8, max_length=128)
    deleted_at: int = Field(gt=0)


class SearchIn(BaseModel):
    query: str = Field(min_length=1, max_length=4000)
    limit: int = Field(default=5, ge=1, le=20)


class ReconcileIn(BaseModel):
    limit: int = Field(default=16, ge=1, le=64)
    after_id: str | None = None

def auth(value: str | None):
    if not settings.token:
        raise HTTPException(503, "Memory gateway token is not configured")
    if not value or not value.startswith("Bearer ") or not secrets.compare_digest(value[7:].encode(), settings.token.encode()):
        raise HTTPException(401, "Invalid bearer token")

@app.get("/health")
def health():
    return {"status": "ok", "service": "automindai-memory-gateway"}

@app.get("/ready")
def ready():
    return {"status": "ready", "embedding_model": settings.embedding_model,
            "embedding_dimension": settings.vector_size,
            "embedding_local_files_only": settings.embedding_local_files_only}


@app.get("/v1/ops/outbox")
def outbox_status(authorization: str | None = Header(default=None)):
    """Authenticated operational view of pending and quarantined sync events."""
    auth(authorization)
    try:
        return store.outbox_status()
    except Exception as exc:
        raise HTTPException(503, f"Memory outbox diagnostics unavailable: {type(exc).__name__}") from exc

@app.post("/v1/ops/reconcile")
def reconcile_memory(payload: ReconcileIn,
                     authorization: str | None = Header(default=None)):
    """Rebuild a bounded slice of the Qdrant index from canonical PostgreSQL rows."""
    auth(authorization)
    cursor = None
    if payload.after_id is not None:
        try:
            cursor = str(uuid.UUID(payload.after_id))
        except ValueError as exc:
            raise HTTPException(422, "after_id must be a UUID") from exc
    try:
        candidates = store.reconciliation_candidates(payload.limit + 1, cursor)
        page = candidates[:payload.limit]
        for item in page:
            if item["deleted_at"] is None:
                item["vector"] = embedder.encode(f"{item['title']}\n{item['body']}")
        result = store.enqueue_reconciliation_batch(page)
        return {
            "scanned": len(page),
            "has_more": len(candidates) > payload.limit,
            "next_cursor": page[-1]["id"] if page else None,
            **result,
        }
    except ValueError as exc:
        raise HTTPException(422, str(exc)) from exc
    except Exception as exc:
        raise HTTPException(503, f"Memory reconciliation unavailable: {type(exc).__name__}") from exc


@app.post("/v1/memory/notes")
def upsert_note(note: NoteIn, authorization: str | None = Header(default=None)):
    auth(authorization)
    try:
        note_id = str(uuid.UUID(note.id))
    except ValueError as exc:
        raise HTTPException(422, "id must be a UUID") from exc
    if note.updated_at > int(time.time() * 1000) + 300000:
        raise HTTPException(422, "updated_at too far in future")
    title, body = note.title.strip(), note.body.strip()
    if not title or not body:
        raise HTTPException(422, "title and body must not be blank")
    try:
        vector = embedder.encode(f"{title}\n{body}")
        accepted = store.upsert(note_id, note.device_id, title, body, note.updated_at, vector)
        return {"stored": bool(accepted), "id": note_id, "embedding_model": settings.embedding_model}
    except ValueError as exc:
        raise HTTPException(422, str(exc)) from exc
    except Exception as exc:
        raise HTTPException(503, f"Memory backend or embedding model unavailable: {type(exc).__name__}") from exc

@app.delete("/v1/memory/notes/{note_id}")
def delete_note(note_id: str, payload: NoteDeleteIn,
                authorization: str | None = Header(default=None)):
    auth(authorization)
    try:
        normalized_id = str(uuid.UUID(note_id))
    except ValueError as exc:
        raise HTTPException(422, "id must be a UUID") from exc
    if payload.deleted_at > int(time.time() * 1000) + 300000:
        raise HTTPException(422, "deleted_at too far in future")
    try:
        deleted = store.delete(normalized_id, payload.device_id, payload.deleted_at)
        return {"deleted": bool(deleted), "id": normalized_id}
    except Exception as exc:
        raise HTTPException(503, f"Memory backend unavailable: {type(exc).__name__}") from exc


@app.post("/v1/memory/search")
def search_memory(query: SearchIn, authorization: str | None = Header(default=None)):
    auth(authorization)
    try:
        vector = embedder.encode(query.query.strip())
        return {"results": store.search(vector, query.limit),
                "embedding_model": settings.embedding_model}
    except ValueError as exc:
        raise HTTPException(422, str(exc)) from exc
    except Exception as exc:
        raise HTTPException(503, f"Memory backend or embedding model unavailable: {type(exc).__name__}") from exc
