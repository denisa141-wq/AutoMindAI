# AutoMindAI Android 0.4.0 — Stage 25 audit

## Scope

Stage25 builds on Stage24 durable memory outbox. The change is limited to the Memory Gateway's outbox lifecycle and operational visibility. Android UI, local SQLite memory, embedding model configuration, API note schema, speech gateway, DevAgent, desktop Qt and UE5 sources were not intentionally changed.

## Root cause addressed

Before Stage25, a permanently failing outbox event stayed pending forever. Because the worker preserved per-note ordering, that event could prevent all later operations for the same note from reaching Qdrant. There was also no authenticated endpoint for inspecting pending/retrying/terminal outbox state.

## Implementation

- Added nullable `dead_lettered_at` and `dead_letter_reason` columns through `ALTER TABLE ... ADD COLUMN IF NOT EXISTS`. Existing rows and note data are preserved. The Stage24 ordering index is retained for rollback compatibility, with a new narrower active-event index added.
- Every event is still retried with bounded exponential backoff. On the 12th failed delivery it is quarantined as a dead letter.
- The worker selects only active pending events. The per-note predecessor check ignores already quarantined events, allowing a later canonical update/delete to proceed.
- Dead-letter records are not removed by the 30-day processed-event cleanup.
- Added `GET /v1/ops/outbox`, protected by the existing bearer token. It returns counts, oldest pending age, max pending attempts and the latest 10 dead-letter metadata rows. It does not return note content, vector data or payloads.
- Recovery is performed by re-submitting the latest canonical upsert or delete through the normal API, which appends a new event after the quarantined event. Replaying an old payload is explicitly unsafe and unsupported.

## Backups

Pre-change copies of `store.py`, `main.py`, `test_store.py`, `test_api.py` and `README.md` are in `backups/stage25-pre-change/`.

## Verification

- Baseline before edits: 32/32 server tests passed.
- Final: Speech Gateway 9/9; Memory Gateway 28/28; total 37/37 passed.
- `python -S -m compileall -q server`: passed.
- API tests verify missing bearer token is rejected and authenticated outbox diagnostics return the store result.
- Store tests verify the 12-attempt quarantine transition, that quarantined rows are excluded from active per-note ordering, and that diagnostic output is bounded and does not include note bodies.
- ZIP integrity and file inventory are checked during packaging.

## Not verified / remaining risks

- No live PostgreSQL server was available. Migration execution, actual PostgreSQL query planning/locking, old-schema upgrade and status-query syntax were not validated against a running database.
- No live Qdrant was available. Real failure injection, retry timing and multi-instance worker behavior remain unverified.
- Quarantining a failed event can leave a vector stale or missing until the latest canonical operation is resubmitted. PostgreSQL remains authoritative; semantic search filters deleted/inactive notes, but active-note ranking may remain stale until repair.
- Dead-letter rows are retained and require later operational archival/cleanup policy; this avoids silent loss but can grow over time.
- Android Gradle/SDK/NDK build, APK output, ARM64 inference and device/offline E2E were not run.

## Operations

After deployment, inspect the queue with:

```bash
curl -fsS -H "Authorization: Bearer $AUTOMINDAI_MEMORY_TOKEN" \
  http://127.0.0.1:8766/v1/ops/outbox
```

No deployment, merge, GitHub operation, remote-server write or DevAgent modification was performed.
