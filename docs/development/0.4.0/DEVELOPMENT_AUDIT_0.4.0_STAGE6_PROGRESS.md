# AutoMindAI 0.4.0 — Stage 6 progress

## Scope completed in this iteration
- Added a persistent `sync_uuid` column to the Android SQLite knowledge-note schema (database version 3).
- Added migration from schema v2 that preserves existing rows and assigns UUIDs to legacy notes.
- New local notes receive a UUID at creation. The existing integer primary key and federated origin fields remain intact.
- Added an authenticated `DELETE /v1/memory/notes/{id}` endpoint. Deletion is scoped to the owning `device_id`.
- PostgreSQL now records durable deletion tombstones. Semantic search filters Qdrant hits against active PostgreSQL rows, so a stale vector cannot make a tombstoned note visible.
- Server upsert rejects cross-device UUID takeover and stale updates; Qdrant is updated only when PostgreSQL accepts the write.
- Added the matching Android gateway delete request method.
- Existing device-federation sync path was not removed or replaced.

## Checks
- `python server/run_tests.py`: PASS, 15/15 tests (speech 6, memory 9).
- `python -m compileall -q server`: exit code 0.
- ZIP integrity: checked in the packaged progress snapshot.

## Not yet completed / limitations
- Added a durable SQLite outbox (`memory_sync_queue`) that is written in the same transaction as a new local note.
- Queue entries coalesce by stable note UUID, retain operation and retry metadata, and survive app restarts.
- Knowledge Library drains the queue when opened, after local saves/deletes, and when Android reports network availability while the screen is active.
- Failed or rejected operations remain queued for later retry.
- Automatic server-to-device reconciliation and full conflict-resolution workflow are not yet wired.
- Android/Kotlin compilation and device tests were not run because the Android build toolchain is not available in this environment.
- Retry is event-driven while Knowledge Library is active and on screen open/save/delete; no app-wide WorkManager background worker has been added.
- Live PostgreSQL/Qdrant behavior was not exercised; API tests use mocks.
- The server migration is additive (`deleted_at`); deployment must run the gateway initialization before clients use deletion.

## Safety
- No GitHub operations were performed.
- No intermediate Git commit was created.
- No existing SQLite notes or federated sync functionality were intentionally removed.
