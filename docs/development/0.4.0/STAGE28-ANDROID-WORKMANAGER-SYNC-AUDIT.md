# AutoMindAI Android 0.4.0 — Stage 28 audit

Date: 2026-12-30  
Base: Stage 27 Android local memory-sync retry and quarantine  
Scope: persistent OS-managed scheduling for the existing SQLite memory-sync queue. The knowledge-library layout, local note format, federation wire protocol, server API schema, and completed memory/UI integration were preserved.

## Changes

### Persistent background scheduling

- Added `androidx.work:work-runtime:2.12.0` and a network-constrained `MemorySyncWorker`.
- Added a periodic six-hour trigger. It only enqueues the unique one-time delivery chain; it does not run a second copy of the queue drain.
- New note/delete events and successfully saved Memory Gateway settings enqueue immediate work when the user's explicit sync setting is enabled.
- Application startup restores the periodic trigger and rechecks the existing SQLite queue if consent is still enabled.
- The unique one-time chain uses `APPEND_OR_REPLACE` for scheduled follow-up retries, `KEEP` for periodic recovery triggers, and `REPLACE` for a new explicit immediate run. The policies preserve a single managed delivery chain and avoid appending work behind a failed/cancelled prerequisite.
- Work only runs while Android reports a connected network. WorkManager persists scheduling across Activity/process lifecycle changes and may defer execution according to OS power/background restrictions; six hours is a periodic interval, not an exact execution deadline.

### Retry, consent and bounded execution

- Existing SQLite database version 4, queue columns, retry timestamps, 300-second backoff cap and 12-attempt quarantine threshold are unchanged.
- WorkManager schedules the next one-time run from the persisted `next_attempt_at` value. Events already due after a bounded batch are revisited after a one-second minimum delay.
- Worker batch size is limited to 3. The HTTPS client has a 150-second call timeout; this bounds ordinary batch duration below Worker's documented ten-minute execution window, while allowing OS preemption and retry.
- Turning sync off updates the consent flag and cancels both unique work names. The worker rechecks consent before each event and closes its active HTTP client when WorkManager stops it.
- Missing/invalid Gateway configuration does not consume queue retry attempts. Saving Gateway settings while sync is enabled triggers an immediate retry; the periodic trigger provides a later recovery check.
- Added a small quarantine status display and explicit "retry transient failures" action. It resets only retry-exhausted local events. Terminal stale-revision/owner-mismatch rejections remain quarantined and are excluded from manual replay so an old payload cannot be blindly resent against a newer server state.

### Queue race correction

- Added conditional acknowledge/failure/rejection operations keyed by note UUID, operation, update timestamp, title and body.
- A worker response for an older snapshot can no longer delete a newer queued edit or apply the old event's retry/quarantine state to a replacement event.
- Existing UUID-only store methods remain available for compatibility; the WorkManager path uses the conditional snapshot methods.
- No SQLite schema migration or queue rewrite was introduced.

## Modified and added files

Modified:
- `android/app/build.gradle.kts`
- `android/app/src/main/java/com/automindai/knowledge/KnowledgeNoteStore.kt`
- `android/app/src/main/java/com/automindai/knowledge/KnowledgeLibraryActivity.kt`
- `android/app/src/main/java/com/automindai/DeviceFederationRuntime.kt`
- `android/app/src/main/java/com/automindai/MainActivity.kt`
- `DEVELOPMENT_AUDIT_0.4.0_STAGE.md`
- `README_UNIFIED_0.4.0.md`

Added:
- `android/app/src/main/java/com/automindai/knowledge/MemorySyncWorkPolicy.kt`
- `android/app/src/main/java/com/automindai/knowledge/MemorySyncWorker.kt`
- `android/app/src/test/java/com/automindai/knowledge/MemorySyncWorkPolicyTest.kt`
- `tools/validation/test_stage28_memory_sync.py`
- This audit report.

Pre-change copies of the five modified production/build files are retained under `backups/stage28-pre-change/`; the unchanged manifest is also saved there as a baseline. Hashes are recorded in `SHA256SUMS`.

## Verification

- Server regression suites: Speech Gateway 9/9 and Memory Gateway 34/34 — 43/43 passed.
- `python -S -m compileall -q server`: passed.
- SQLite queue behavior simulations: 5/5 passed, covering exact acknowledgement, stale-response protection, transient quarantine release and terminal-rejection preservation.
- Store source guard: 1/1 passed; the conditional snapshot comparison remains in the Kotlin store.
- WorkManager/Activity integration checks: 8/8 passed, covering removal of Activity-owned retry/network loops, network constraints, unique work, consent enforcement, startup/settings recovery, bounded batches and safe replay wiring.
- Total Stage28-specific regression checks: 14/14 passed.
- Kotlin scheduling-policy smoke compile/run: passed.
- `KnowledgeNoteStore.kt`, `MemorySyncWorker.kt` and `MemorySyncWorkPolicy.kt` passed Kotlin type-check against minimal local Android/WorkManager API stubs. This validates Kotlin syntax and expected call shapes, but does not replace compilation against the real Android/WorkManager artifacts.
- Official AndroidX release notes list WorkManager 2.12.0 as released on 2026-09-23 with minSdk 24; this project targets minSdk 26. The selected artifact meets the configured minimum SDK. The real artifact was not resolved in this environment.
- Stage27 source archive integrity and working-tree equivalence were verified before changes. The Stage28 archive is checked separately after creation; `android/gradlew` executable mode is retained.

## Not verified / remaining limitations

- Full Gradle Android compilation, Android/JUnit test execution, APK/ARM64 packaging, emulator/device testing, and live WorkManager scheduling are not verified. Android SDK environment variables are unset, no Gradle 9.9.4 distribution is cached, and the environment previously failed to resolve `services.gradle.org`.
- The actual WorkManager 2.12.0 artifact was not resolved or compiled in this environment. A real build is still required to validate dependency resolution, manifest merging, and Android API compatibility.
- WorkManager scheduling is subject to Android OS quotas, Doze and force-stop behavior. A user force-stop prevents background delivery until the app is launched again; periodic work is not an exact timer.
- No real HTTPS Gateway call, connectivity-loss test, app-upgrade migration on device, or multi-device conflict test was available.
- The UI displays counts of retryable transient quarantine entries and terminal Gateway rejections. Manual replay is limited to retry-exhausted transient events; terminal stale-revision/owner-mismatch events remain retained for separate data reconciliation and cannot be manually resent from this action.

## Compatibility and safety decision

- Stage 27 remains the rollback baseline and is preserved as the input tree.
- No existing note, queue row, user setting, or schema field is deleted or reinitialized.
- Sync remains opt-in and local SQLite remains available without internet. WorkManager only sends data when consent is enabled and a valid Gateway URL/token are configured.
- Server, PostgreSQL, Qdrant, DevAgent, GitHub and remote server state were not changed.
- Stage28 is a source/integration package, not an APK release or approval to merge into the server branch.
