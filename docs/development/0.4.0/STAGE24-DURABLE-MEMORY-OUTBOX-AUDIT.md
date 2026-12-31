# AutoMindAI Android 0.4.0 — Stage24 durable memory outbox

Date: 2026-12-30
Base: Stage23 reliability candidate
Scope: PostgreSQL-to-Qdrant memory synchronization. Android source, model identity, public API routes, and existing security gates were not intentionally changed.

## Implementation

1. Added `memory_outbox` with durable event IDs, note IDs, operation, JSONB vector/payload, attempts, last error, retry time, and processed timestamp.
2. Upsert/delete writes now commit the PostgreSQL note/tombstone and outbox event atomically.
3. Qdrant delivery is at-least-once. A crash after Qdrant succeeds but before the outbox acknowledgement may replay the operation; Qdrant upsert/delete are idempotent by point ID.
4. Added best-effort immediate delivery and an asynchronous FastAPI lifespan worker that retries pending events every two seconds.
5. Added per-note ordering and `FOR UPDATE SKIP LOCKED` claiming so multiple workers do not intentionally apply later events for a note before earlier pending events.
6. Added exponential retry backoff capped at 300 seconds and cleanup of processed events older than 30 days. Pending events are not pruned.
7. Kept PostgreSQL authoritative for note text and tombstones; semantic search filters Qdrant hits against active PostgreSQL rows.

## API semantics

`stored: true` means the note and its outbox event committed in PostgreSQL. It does not promise that Qdrant has already applied the vector. Semantic-search freshness can lag during Qdrant outage, but stale/deleted note text is filtered from results.

## Validation

- `python server/run_tests.py`: PASS, 32/32
  - Speech Gateway: 9/9
  - Memory Gateway: 23/23
- `python -S -m compileall -q server`: PASS
- Regression coverage includes note/outbox commit ordering, Qdrant failure retention, successful retry after recovery, delete delivery, per-note event-order query, retry backoff, and invalid batch size.
- Backups: four original Stage23 files under `backups/stage24-pre-change/`.

## Remaining risks and required integration checks

- Delivery is at-least-once, not distributed exactly-once. Qdrant mutations are replayable, and PostgreSQL acknowledgement makes successful events stop retrying.
- The worker holds PostgreSQL outbox row locks while calling Qdrant. Qdrant timeout is configured at five seconds; sustained outage can hold a bounded batch transaction open. Production load testing should validate this choice.
- A permanently invalid event remains pending and blocks later events for the same note; the bounded backoff prevents tight retry loops, but operator visibility/dead-letter handling is still a future improvement.
- PostgreSQL/Qdrant integration and multi-instance contention were not exercised against live services. Apply the schema migration first in a staging environment and verify query plans, transaction behavior, and restart recovery.
- Android SDK/NDK/Gradle and device are unavailable here. Kotlin tests, APK build, ARM64 build, model inference, and offline Android E2E remain unverified.
- No server deployment, GitHub operation, merge, or DevAgent modification was performed.

## Decision

Stage24 is a local working candidate with passing unit tests, not a production deployment or APK release. Keep Stage23 as rollback baseline.
