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
