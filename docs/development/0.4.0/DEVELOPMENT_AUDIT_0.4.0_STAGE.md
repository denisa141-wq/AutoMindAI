# AutoMindAI 0.4.0 — stage audit

## Changes in this stage
- Memory gateway generates embeddings server-side with one configured multilingual 384-dimensional model for both note indexing and search.
- Android remote memory client sends text and metadata; it no longer accepts client-generated vectors.
- Added API tests for authenticated write, authenticated search, and rejection before embedding/storage on missing credentials.
- Fixed whitespace normalization for search text.
- Fixed PostgreSQL conflict updates to keep `device_id` synchronized with the winning note revision.

## Checks performed
- `server/memory_gateway`: 5 tests passed.
- `server/speech_gateway`: 6 tests passed.
- Python compileall over `server`: passed.
- ZIP integrity: to be checked after packaging.

## Not verified
- Android Gradle build: blocked because Gradle distribution download failed with `UnknownHostException: services.gradle.org`.
- Android instrumentation/device tests: not run.
- Live embedding model download and inference: not run.
- PostgreSQL/Qdrant deployment and recovery: not run.
- Faster-Whisper and Qwen3-TTS live model inference: not run.
- Android-to-server end-to-end TLS/network flow: not run.
- Unreal Engine 5.6 editor/runtime and physical-device validation: not available in this environment.

## Operational notes
- SQLite remains Android's offline source of truth.
- Remote semantic memory is optional and requires a configured HTTPS endpoint and bearer token.
- The embedding model must be present in the persistent model cache before offline inference can work.
- No GitHub operations were performed.


## Stage 16 — audit, inventory and model-state fix (2026-12-29)

- Full archive inventory and source audit recorded in `DEVELOPMENT_AUDIT_0.4.0_STAGE16_AUDIT_FIXES.md`.
- Fixed stale model `READY` state after a failed SHA-256 verification or missing/unaccepted installed model.
- Added a regression test for completed-transfer state resolution; original source/test files backed up with `.pre-stage16-state-fix.bak`.
- Re-ran server tests: 15/15 passed; Python compileall passed; CMake configure passed.
- Android tests and ARM64 build remain unverified because Android SDK/NDK/Gradle are unavailable. Fresh host native build attempt was interrupted by the sandbox execution limit and is not counted as passed.
- No GitHub or remote server operations performed.


## Stage 17 — code quality and performance optimization (2026-12-29)

- Moved periodic Qwen DownloadManager status reads off the UI thread onto the existing lifecycle executor.
- Added coalescing for status refreshes and exception-safe flag reset to prevent queue buildup and stuck refresh state.
- Added resource-bounded Gradle settings (2 GB heap, two workers, build cache) and root EditorConfig.
- Server tests: 15/15 passed; Python compileall passed; CMake configure passed; Stage 17 static checks passed.
- Android compilation, ARM64 NDK build and device tests remain unverified due unavailable SDK/NDK/Gradle.


## Stage 18 — Qwen presentation extraction

- Extracted Qwen download status/button mapping from MainActivity into `QwenDownloadPresentation`.
- Added JVM unit tests for READY, QUEUED, FAILED/CANCELLED, and unknown states.
- Preserved Stage16 integrity fix and Stage17 asynchronous/coalesced polling; pre-change MainActivity backup retained.
- Static checks 11/11 on re-audit; Speech Gateway 6/6; Memory Gateway 9/9; Python compileall exit 0.
- Android/Kotlin tests and APK/ARM64/JNI/device inference remain unverified due unavailable build environment. No GitHub/server changes.

- Local merge-readiness limitations and required remote validation steps: `DEVELOPMENT_AUDIT_0.4.0_STAGE18_MERGE_READINESS.md`.

## Stage 19 — local build entrypoint and documentation reconciliation (2026-12-30)

- Restored the executable bit on `android/gradlew` in the working tree. The Stage 18 ZIP stored it as mode `0644`, which prevents the documented `./gradlew` invocation from starting after extraction.
- Added host-only JNI header discovery in CMake (`find_package(JNI)` when `NOT ANDROID`); Android NDK builds continue using the NDK-provided JNI headers.
- Vendored llama.cpp host CMake configure and `automindai_native` shared-library build passed. `ldd` dependencies resolved; all four JNI exports were present; a Java smoke harness passed native library load/version/unload.
- Added a current-status clarification to `ANDROID_LOCAL_QWEN_RUNTIME.md`: the Qwen DownloadManager provisioning UI is wired, but READY does not prove inference.
- Preserved the original wrapper and audit files in `backups/`.
- Source-only Stage 18 patch reverse-check passed. The patch's audit-document hunk does not apply because the archive already contains a newer 11/11 static-check result; the newer archive report was retained.
- Server gateway tests: 15/15 passed; Python compileall passed.
- Android Gradle/Kotlin/APK build remains blocked: Gradle distribution is not cached, DNS resolution for `services.gradle.org` fails, and Android SDK/NDK are not installed in this environment.


## Stage 21 — JNI defensive validation harness (2026-12-30)

- Added a reusable host-only Java JNI smoke harness and runner under `tools/validation/`; no app runtime code or protocol was changed.
- JNI C++ translation unit passed a strict host syntax check (`-Wall -Wextra -Wpedantic`).
- Defensive smoke passed: native version, reject generation while unloaded, reject empty prompt/invalid token count, reject empty or missing path, reject invalid GGUF header, and tolerate repeated unload.
- ASan/UBSan full rebuild was attempted but timed out during vendored llama.cpp compilation; no sanitizer pass is claimed.
- Android SDK/NDK/Gradle and device validation remain outstanding. Stage21 is not an APK release or merge approval.


## Stage 23 — memory consistency and inference concurrency hardening (2026-12-30)

- Serialized SentenceTransformer embedding inference to bound peak CPU memory and avoid concurrent access to the shared model.
- Validated embedding vector dimension and finite numeric values before any Qdrant query or PostgreSQL mutation.
- Moved Qdrant upsert/delete calls into the corresponding PostgreSQL transaction scope while the affected row lock is held. This prevents reverse-order Qdrant writes for concurrent updates to the same note and rolls back the PostgreSQL transaction when Qdrant rejects the operation. This is not a distributed atomic commit: a PostgreSQL commit failure after a successful Qdrant mutation can still require reconciliation.
- Serialized Faster-Whisper inference and consumed the lazy segment iterator under the lock.
- Added regression tests for embedding/Whisper/TTS serialization, invalid vector rejection, transaction ordering, and rollback on Qdrant failure.
- Server gateway tests: 28/28 passed (Speech 9/9, Memory 19/19); `python -S -m compileall -q server` passed.
- No live PostgreSQL/Qdrant cluster, live model inference, Android SDK/NDK build, APK build, ARM64/device inference, or offline device E2E was available; these remain unverified.
- Stage22 was preserved as the baseline and pre-Stage23 versions of all six changed files were backed up under `backups/stage23-pre-change/`. No GitHub, remote server, or DevAgent operations performed.


## Stage 24 — durable memory synchronization outbox (2026-12-30)

- Added `memory_outbox` in PostgreSQL. Note upserts/deletes and their Qdrant delivery events are committed atomically in the same PostgreSQL transaction.
- Added an at-least-once delivery worker. Immediate best-effort delivery keeps normal latency low; a lifecycle-managed asynchronous worker retries pending events after transient failures and process restarts.
- Added per-note event ordering, PostgreSQL `FOR UPDATE SKIP LOCKED` claims for multi-instance workers, idempotent Qdrant upsert/delete replay, bounded exponential retry backoff (maximum 300 seconds), and 30-day cleanup of processed events only.
- Preserved PostgreSQL as the source of truth. Search still filters Qdrant hits against active PostgreSQL rows and does not expose deleted/stale note text.
- Clarified API semantics: `stored: true` confirms PostgreSQL note plus outbox event commit, not immediate Qdrant visibility.
- Added tests for atomic note/outbox ordering, retained events after Qdrant failure, retry after recovery, delete delivery, per-note ordering query, bounded retry backoff, and invalid batch size.
- Server gateway tests: 32/32 passed (Speech 9/9, Memory 23/23); `python -S -m compileall -q server` passed.
- Backups of four original Stage23 files retained under `backups/stage24-pre-change/`.
- Live PostgreSQL/Qdrant multi-instance integration, failure injection against real services, migration on production data, Android build/APK, and device E2E remain unverified. No server deployment, GitHub operation, merge, or DevAgent modification performed.


## Stage 25 — outbox quarantine and operational visibility (2026-12-30)

- Added non-destructive PostgreSQL migrations for `dead_lettered_at` and `dead_letter_reason`; no existing notes or outbox rows are deleted or rewritten by this migration.
- Outbox delivery now quarantines an event after 12 failed attempts. Quarantined events remain stored for diagnosis but no longer block later events for the same note. Per-note ordering remains enforced among active pending events.
- Added authenticated `GET /v1/ops/outbox` diagnostics with counts for pending, quarantined and processed events, oldest pending age, maximum pending retry count, and up to 10 recent dead letters. Diagnostic output excludes note bodies, payloads and vectors.
- Added a safe recovery procedure: resubmit the latest canonical upsert/delete via the normal API to create a fresh event. Old payloads must not be replayed because they can overwrite a newer note state.
- Added tests for dead-letter transition, release of per-note ordering after quarantine, status aggregation/limits, authenticated API access, and redaction of note content.
- Server gateway tests: 37/37 passed (Speech 9/9, Memory 28/28); `python -S -m compileall -q server` passed.
- Backups of the five pre-Stage25 files are retained under `backups/stage25-pre-change/`.
- A live PostgreSQL migration, real Qdrant failure/recovery, multi-instance worker race, production load and Android build/APK/device validation were not available and are not claimed. No GitHub, remote server, or DevAgent operations performed.


## Stage 26 — bounded PostgreSQL-to-Qdrant reconciliation (2026-12-30)

- Added UUID-keyset pagination over canonical PostgreSQL notes, including tombstones.
- Added authenticated `POST /v1/ops/reconcile` with a 1..64 row bound. Active notes are re-embedded by the configured server model; tombstones produce delete repairs.
- Reconciliation revalidates and locks each note row before appending its repair to the durable outbox. A concurrent edit/delete causes the stale candidate to be skipped. Repairs are appended behind existing per-note events; the endpoint does not bypass the outbox or write to Qdrant directly.
- Added a standard-library client script `server/memory_gateway/scripts/reconcile_memory.py` for a complete cursor-paginated sweep. The script defaults to 16 notes per request to bound CPU/memory pressure and reports enqueue counts; Qdrant delivery remains asynchronous.
- Added tests for cursor pagination, row-lock/revision revalidation, active upsert and tombstone delete event creation, invalid-vector rejection, authenticated API access, bounded pages and cursor continuation.
- Server gateway tests: 43/43 passed (Speech 9/9, Memory 34/34); compileall and script help checks passed.
- Live PostgreSQL locking/migration, Qdrant restore, concurrent production writes, throughput and resource profiling were not available and are not claimed. Orphan Qdrant points without a corresponding PostgreSQL row are not purged by this sweep; they remain inaccessible through search filtering. Android build/APK/device validation remains outstanding.
- Pre-Stage26 backups are retained under `backups/stage26-pre-change/`. No server deployment, GitHub operation, merge or DevAgent modification performed.


## Stage 27 — Android local memory-sync retry and quarantine (2026-12-30)

- Upgraded the local knowledge database schema from version 3 to 4 using additive column checks. Existing notes and pending queue rows are preserved; previously queued rows become immediately eligible for delivery.
- Added persisted due timestamps, bounded exponential retry backoff (maximum 300 seconds), and a 12-attempt local quarantine state. Quarantined events remain stored with their last error/reason; they are not silently discarded.
- Terminal gateway rejection (`stored=false` / `deleted=false`, used for stale revision or owner mismatch) is quarantined immediately rather than retried indefinitely.
- Added one serialized retry scheduler while Knowledge Library Activity is alive. The scheduler is cancelled when sync consent is disabled; consent is rechecked before every outbound queue item and optional federation send. Already in-flight requests cannot be recalled after consent is revoked.
- Normalized the Memory Gateway base URL when saving settings and constructing requests.
- Preserved pre-change production Kotlin files and the policy test in `backups/stage27-pre-change/`.
- Server regression suites: 43/43 passed (Speech 9/9, Memory 34/34); server `compileall` and reconciliation CLI help checks passed. SQLite schema/data-preservation simulation and isolated Kotlin retry-policy smoke passed.
- Full Android Gradle compile, JUnit execution, APK/ARM64/device E2E, and live gateway behavior remain unverified because Android SDK/NDK and Gradle distribution are unavailable. Kotlin parser-only invocation had expected unresolved Android/project dependency errors and is not counted as a compile pass.
- Local automatic retry is Activity-lifecycle-scoped, not an OS-guaranteed background worker. Quarantined local events are preserved but this stage does not yet include a user-facing manual replay screen.
- No server deployment, GitHub operation, merge, or DevAgent modification performed.


## Stage 28 — persistent Android memory sync with WorkManager (2026-12-30)

- Integrated `androidx.work:work-runtime:2.12.0` and a network-constrained worker for the existing SQLite memory-sync queue.
- Added a six-hour periodic recovery trigger that enqueues (rather than duplicates) a unique one-time delivery chain. New note/delete events, application startup and saved Gateway settings trigger immediate work when the user's explicit sync consent is enabled.
- WorkManager schedules follow-up attempts from the existing persisted `next_attempt_at`; SQLite retry/quarantine behavior and database version 4 remain unchanged.
- Bounded worker batches to three events; disabled consent cancels both unique work names, is rechecked before each item, and closes an in-flight HTTP client when work is stopped.
- Added conditional event acknowledgements/failure updates, so a response for an old queue snapshot cannot remove or quarantine a newer edit to the same note.
- Added a quarantine status display and explicit replay of retry-exhausted transient events. Terminal stale-revision/owner-mismatch Gateway rejections remain excluded from replay to avoid resending stale payloads.
- Preserved pre-change production/build files under `backups/stage28-pre-change/`.
- Verification: server tests 43/43; server compileall passed; Stage28-specific regression checks 14/14 (SQLite queue simulations 5/5; Store source guard 1/1; WorkManager/Activity integration checks 8/8); Kotlin scheduling-policy smoke passed; Store/Worker/Policy Kotlin type-check against local API stubs passed.
- Full Android Gradle compile, JUnit execution against the actual Android runtime, WorkManager scheduling on device, APK/ARM64 build and device E2E remain unverified: Android SDK is not installed/configured and Gradle 9.9.4 distribution is not cached. The local stub type-check is not represented as a full Android build.
- WorkManager timing remains subject to Android OS background restrictions; periodic interval is not an exact deadline. Local dead-letter inspection/manual replay is still outstanding.
- No server deployment, GitHub operation, merge, or DevAgent modification performed.


## Stage 29 — full audit, transactional deletion and idempotent legacy sync backfill (2026-12-30)

- Audited the Stage28 Android-focused package and compared every archived source file against the Stage29 working copy. All 1,525 Stage28 files are retained; four production files are modified and the rest of the baseline is unchanged.
- Fixed local note deletion so removing the SQLite row and enqueueing its Gateway tombstone are one transaction. If tombstone insertion fails, the note deletion rolls back. Remote-origin notes are not re-exported as local deletes.
- Added consent-gated, bounded backfill for local notes created before the durable sync queue existed. It does not overwrite queued retries, terminal rejections or quarantine state.
- Prevented repeated uploads after successful backfill: `synced_updated_at` tracks the exact acknowledged revision. ACK and the marker update are transactional and conditional on the full event snapshot; stale ACKs cannot mark a newer revision as synced.
- Added an indexed legacy-backfill path and explicit `ACCESS_NETWORK_STATE` manifest permission.
- Kept SQLite `user_version` at 4 intentionally. The extra column/index are added idempotently in `onOpen()` under a transaction so a Stage28 binary can reopen the database after rollback and ignore additive metadata. Read-only database opens skip the schema extension.
- Added Android instrumentation coverage for atomic delete rollback, local-vs-remote ownership, backfill, quarantine preservation, successful ACK idempotency, stale ACK handling, and v4 database preservation. Added 15 Stage29 source/SQLite regression checks.
- Verification: Speech 9/9, Memory 34/34, Stage28 regression 14/14, Stage29 regression 14/14, server compileall, Manifest XML, Gradle wrapper shell syntax and Kotlin Store/instrumentation source type-check against local API stubs all passed. Android instrumentation tests were authored but not executed.
- Pre-change backups and SHA256 list are stored under `backups/stage29-pre-change/`. The Stage28 archive remains the package-level rollback baseline.
- Android Gradle build/APK/ARM64/device E2E and real PostgreSQL/Qdrant E2E remain unverified: Android SDK/NDK and Gradle distribution are unavailable; live services are not connected. No GitHub operation, server deployment, DevAgent modification or Desktop Commander call performed.
- The supplied archive has no `.git` metadata and omits desktop Qt, UE5 and DevAgent source trees; this audit therefore does not certify the full monorepo or remote-agent changes.
