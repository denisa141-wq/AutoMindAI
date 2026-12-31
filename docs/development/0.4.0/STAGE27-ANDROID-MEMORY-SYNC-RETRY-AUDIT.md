# AutoMindAI Android 0.4.0 — Stage 27 audit

Date: 2026-12-30
Base: Stage 26 PostgreSQL-to-Qdrant reconciliation package
Scope: Android local SQLite memory-sync queue and its HTTPS client. The knowledge-library screen layout, note format, federation protocol, server API schema, and completed memory/UI integration were not redesigned.

## Changes

### Durable local retry state

- Bumped the local knowledge database version from 3 to 4.
- Added `next_attempt_at`, `dead_lettered_at`, and `dead_letter_reason` to `memory_sync_queue` through additive schema checks (`PRAGMA table_info` followed by `ALTER TABLE` only when a column is missing).
- Preserved existing queue rows, attempts, last-error text, note records, and indexes. Existing queued events default to due immediately (`next_attempt_at = 0`).
- Added an index for due/non-quarantined queue lookup.
- Enqueueing a new operation for the same note UUID resets retry/quarantine metadata so a replacement operation can be delivered.

### Retry, quarantine, and ordering

- Queue reads now select only due events that are not quarantined, with deterministic due-time/update-time ordering.
- Transient failures persist an exponentially increasing retry delay, capped at 300 seconds.
- After 12 failed attempts, an event is quarantined locally and retained with its last error/reason; it is not deleted.
- An explicit successful HTTP response with `stored=false` / `deleted=false` is treated as a terminal stale-revision/owner rejection and quarantined immediately rather than retried forever.
- Successfully delivered events are removed from the local queue as before.

### Activity lifecycle and consent

- Replaced the generic single-thread executor with a single-thread scheduled executor so retries are serialized with note operations.
- While the Knowledge Library Activity remains alive and synchronization is enabled, the next persisted retry is scheduled; disabling the sync toggle cancels the scheduled retry.
- The consent flag is rechecked before every item in a batch and before optional federation sends from save/delete paths. A request already in flight when the user disables sync cannot be recalled, but the next queued item is not started.
- The network-available callback and Activity startup continue to trigger an immediate queue drain. Pending work survives process/activity shutdown in SQLite and is reconsidered on the next Activity start or network-available callback.
- This is not a WorkManager job or an always-running background service. Retry scheduling is Activity-lifecycle-scoped; no OS-guaranteed background delivery is claimed.

### Gateway URL normalization

- Base URLs are trimmed and trailing `/` characters removed both when settings are saved and before requests are constructed, avoiding accidental `//v1/...` paths.
- Existing HTTPS-only validation, bearer-token handling, and request schemas remain unchanged.

## Backups and modified files

Pre-change copies are stored under `backups/stage27-pre-change/` for the four modified production Kotlin files and the policy test.

Modified:
- `android/app/src/main/java/com/automindai/knowledge/KnowledgeNoteStore.kt`
- `android/app/src/main/java/com/automindai/knowledge/KnowledgeLibraryActivity.kt`
- `android/app/src/main/java/com/automindai/knowledge/RemoteSemanticMemoryGateway.kt`
- `android/app/src/main/java/com/automindai/ai/EncryptedAiSettings.kt`
- `android/app/src/test/java/com/automindai/knowledge/KnowledgeNotePolicyTest.kt`

No Android UI layout, server source, protocol definition, DevAgent source, or GitHub state was changed in Stage 27.

## Verification

- `python server/run_tests.py`: PASS — Speech Gateway 9/9, Memory Gateway 34/34 (43/43 total).
- `python -S -m compileall -q server`: PASS.
- Stage 26 reconciliation client `--help`: PASS.
- SQLite migration simulation from the Stage 26 queue schema to the Stage 27 schema: PASS. A pre-existing queued row retained its UUID, operation, title/body, update timestamp, attempts and last error; new columns received safe defaults; due/backoff/quarantine filters behaved as expected.
- Isolated Kotlin policy smoke test: PASS for retry-delay values, the 12-attempt quarantine threshold, and base-URL normalization.
- `kotlinc` parsing attempt found no syntax-pattern errors in changed Kotlin sources, but could not perform a full compile because Android SDK and project dependency classes are not available in this environment. Unresolved Android/OkHttp/project references make that invocation non-successful and it is not counted as an Android compile pass.

## Not verified / remaining limitations

- Android Gradle compilation, Android/JUnit test execution, APK generation, ARM64 packaging, emulator/device testing, and offline device E2E were not possible because Android SDK/NDK and a cached Gradle distribution are unavailable here.
- The SQLite migration was exercised with Python's SQLite engine as a schema/data-preservation simulation, not by running Android `SQLiteOpenHelper` on a device.
- Real Memory Gateway HTTP responses, authentication recovery, network loss during an in-flight call, and multi-device conflict cases were not tested against a live server.
- Quarantined local events are retained and logged; this stage does not add a user-facing manual replay control. A later operational UI should provide inspection and safe retry of selected events.
- Automatic retry is Activity-lifecycle-scoped rather than guaranteed while the app process/activity is stopped. SQLite retains queued work for the next eligible trigger.

## Compatibility and safety decision

The change is additive to the local queue schema and preserves existing queued content. It does not alter the wire protocol or remote database schema. Stage 26 remains available as the rollback baseline. No server deployment, GitHub operation, merge, or DevAgent modification was performed.
