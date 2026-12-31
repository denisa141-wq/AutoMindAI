# AutoMindAI Memory Gateway 0.4.0

PostgreSQL stores durable note metadata/content. Qdrant stores semantic vectors and payloads. Android's SQLite `KnowledgeNoteStore` remains the offline-first local source of truth; this gateway is an optional synchronized semantic layer.

## Unified embeddings

The gateway now generates embeddings itself for both writes and searches. Android sends text only, so a client cannot accidentally index with one model and query with another. Default encoder: `sentence-transformers/paraphrase-multilingual-MiniLM-L12-v2` (384 dimensions), CPU inference, normalized vectors.

The model is loaded lazily. With `EMBEDDING_LOCAL_FILES_ONLY=false`, the first embedding request downloads model files into the persistent `automindai_model_cache` volume. After the cache is populated, set `EMBEDDING_LOCAL_FILES_ONLY=true` to enforce offline-only loading. If model files are absent while offline-only is enabled, embedding requests return HTTP 503; no fake vectors are generated.

## Deployment

Set `POSTGRES_PASSWORD` and copy `.env.example` to `.env`; set a strong `AUTOMINDAI_MEMORY_TOKEN`. Then run:
```bash
docker compose up -d --build
```
The API binds to `127.0.0.1:8766`. Put it behind the trusted TLS reverse proxy for Android access. Never expose Postgres or Qdrant publicly. Back up PostgreSQL, Qdrant, and model-cache volumes.

## API

- `POST /v1/memory/notes`: authenticated JSON `id` (UUID), `device_id`, `title`, `body`, `updated_at` (ms). Server generates the vector.
- `POST /v1/memory/search`: authenticated JSON `query`, `limit`. Server uses the same encoder.
- `GET /health`: process liveness.
- `GET /ready`: configured model/dimension information (does not prove weights are cached or inference works).

PostgreSQL schema and Qdrant collection are initialized during application startup. Live deployment, database availability, model download and real inference still require runtime verification.


## Durable PostgreSQL-to-Qdrant synchronization (Stage 24)

Note mutations and their `memory_outbox` events are committed in the same PostgreSQL transaction. A background worker and best-effort immediate delivery apply those events to Qdrant. Delivery is **at least once**: a crash after a successful Qdrant call but before the PostgreSQL acknowledgement can replay an idempotent upsert/delete.

- Events are processed in event order per note; `FOR UPDATE SKIP LOCKED` allows multiple gateway instances to share pending work without intentionally reordering one note's events.
- Qdrant failures remain pending and use bounded exponential retry backoff (up to 300 seconds).
- Processed events older than 30 days are pruned at startup; pending events are never pruned by this cleanup.
- PostgreSQL remains the source of truth for note text and tombstones. A pending vector update may temporarily reduce semantic-search freshness, but stale/deleted note text is filtered from search results.
- `stored: true` means the PostgreSQL note and its durable outbox event were committed; it does not guarantee that Qdrant has already received the vector.


## Outbox quarantine and operational diagnostics (Stage 25)

- Delivery failures retry with the existing capped exponential backoff. After 12 failed attempts an event is quarantined as a dead letter; it is retained for diagnosis and no longer blocks later operations for the same note.
- A quarantined event can leave a vector stale or missing, but PostgreSQL remains authoritative and search still filters deleted/inactive notes. The gateway does not silently discard the event or claim Qdrant is synchronized.
- `GET /v1/ops/outbox` exposes authenticated aggregate counts, oldest pending age, maximum pending retry count, and up to 10 recent dead letters. It never returns note bodies or vectors. The endpoint uses the same bearer token as the gateway API.
- To repair a quarantined note, resubmit its latest canonical upsert or delete operation through the normal API so a new event is appended after the quarantined one. Do not replay an old event payload directly: it could overwrite newer state.
- Dead-letter rows are not covered by the processed-event retention cleanup and remain available for operator diagnosis.

## On-demand vector-index reconciliation (Stage 26)

`POST /v1/ops/reconcile` rebuilds a bounded page of the Qdrant index from canonical PostgreSQL rows. Active notes are re-embedded with the gateway's configured model and appended as `upsert` events; tombstones are appended as `delete` events. Repairs use the existing durable outbox and never write to Qdrant directly.

Each candidate is revalidated while its PostgreSQL note row is locked. If the note changes after it was read or while its embedding is computed, that stale repair is skipped. Repair events are appended after prior per-note events, so an earlier event that later enters dead-letter quarantine cannot permanently block the repair. Pagination is UUID-keyset based; `limit` is 1..64 and `after_id` is the previous response's `next_cursor`.

Run a complete sweep from the project root (prefer a smaller batch on low-memory hosts):

```bash
export AUTOMINDAI_MEMORY_URL=http://127.0.0.1:8766
export AUTOMINDAI_MEMORY_TOKEN='your-gateway-token'
python server/memory_gateway/scripts/reconcile_memory.py --batch-size 16
```

The script uses only the Python standard library. It enqueues repairs; delivery to Qdrant continues asynchronously. Inspect `GET /v1/ops/outbox` after the sweep. The reconciliation does not remove orphan Qdrant points whose IDs have no PostgreSQL row; search remains protected because PostgreSQL filters all returned IDs against active notes.
