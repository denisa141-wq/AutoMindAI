# AutoMindAI Android 0.4.0 — Stage 26 audit

## Scope

Stage26 adds an on-demand bounded reconciliation path from PostgreSQL canonical memory rows into the existing Stage24/25 durable Qdrant outbox. No Android UI, SQLite memory schema, note API schema, embedding model choice, speech service, DevAgent, desktop Qt or UE5 runtime code was intentionally changed.

## Problem addressed

Stage24 made Qdrant writes durable through an outbox and Stage25 prevented permanently failing events from blocking later per-note events. Neither stage provided a way to repair a missing or stale Qdrant vector after a long outage, quarantine event, partial restore or index loss.

## Implementation

- `MemoryStore.reconciliation_candidates()` reads a bounded UUID-keyset page of PostgreSQL notes, including tombstones.
- The authenticated `POST /v1/ops/reconcile` route accepts `limit` (1..64) and optional UUID `after_id`. It computes embeddings only for active notes; tombstones need no embedding.
- `enqueue_reconciliation_batch()` locks each PostgreSQL note row and checks its revision/content again before enqueuing. An edit/delete that wins the race makes the candidate stale and it is skipped.
- Reconciliation events are deliberately appended behind existing events for that note. They are never sent directly to Qdrant. This preserves Stage24's at-least-once delivery ordering, Stage25 dead-letter behavior and retry semantics.
- Deleted notes append delete repairs; active notes append current vectors and canonical payloads.
- `scripts/reconcile_memory.py` runs a full cursor-paginated sweep with standard-library HTTP, default batch size 16 and no additional dependencies.

## Backups

Pre-change copies of the changed Memory Gateway store, API, tests, README and project audit are retained under `backups/stage26-pre-change/`.

## Verification

- Final server tests: Speech Gateway 9/9, Memory Gateway 34/34, total 43/43 passed.
- `python -S -m compileall -q server`: passed.
- `python server/memory_gateway/scripts/reconcile_memory.py --help`: passed.
- Unit tests cover keyset pagination, candidate row locking and revision revalidation, upsert/delete repair enqueuing, changed-row skip, invalid-vector rejection, bearer-token enforcement and cursor continuation.
- Final archive inventory and ZIP integrity are checked during packaging.

## Not verified / remaining risks

- No live PostgreSQL server was available. `SELECT ... FOR UPDATE` behavior under concurrent production transactions, real SQL execution, lock contention and long-running pagination require deployment-side validation.
- No live Qdrant server was available. Actual collection recovery and semantic search improvement after a full sweep were not tested.
- The sweep recomputes embeddings for every active note. It is intentionally bounded to pages of at most 64 and defaults to 16; on small hosts operators should retain a small batch size and watch CPU/memory and the outbox endpoint.
- Qdrant points with IDs that have no corresponding PostgreSQL row are not deleted by this reconciliation. They cannot surface in search because search results are filtered through PostgreSQL, but they may consume index storage.
- The sweep queues durable repairs; the HTTP response does not imply that Qdrant has finished applying them. Check `GET /v1/ops/outbox` after the script completes.
- Android Gradle/SDK/NDK build, APK output, ARM64 inference and device/offline E2E were not run.

## Runbook

```bash
export AUTOMINDAI_MEMORY_URL=http://127.0.0.1:8766
export AUTOMINDAI_MEMORY_TOKEN='your-gateway-token'
python server/memory_gateway/scripts/reconcile_memory.py --batch-size 16
curl -fsS -H "Authorization: Bearer $AUTOMINDAI_MEMORY_TOKEN" \
  "$AUTOMINDAI_MEMORY_URL/v1/ops/outbox"
```

No deployment, merge, GitHub operation, remote-server write or DevAgent modification was performed.
