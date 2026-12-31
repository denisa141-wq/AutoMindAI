# AutoMindAI Android 0.4.0 — Stage23 reliability hardening

Date: 2026-12-30
Base: Stage22 safe merge candidate
Scope: server-side memory and speech gateway reliability. No Android UI, protocol, model identity, or security policy was intentionally changed.

## Changes

### Memory gateway
- Added serialized `SentenceTransformer.encode` calls to prevent simultaneous inference on the shared model and reduce peak RAM pressure.
- Added strict embedding vector validation: numeric values, configured dimension, and finite values only.
- Moved Qdrant upsert/delete into the PostgreSQL transaction scope while the affected row lock is held. This prevents concurrent updates to the same note from writing Qdrant in reverse order and ensures a Qdrant operation failure rolls back the corresponding PostgreSQL transaction.

### Speech gateway
- Added a dedicated lock around Faster-Whisper inference.
- Kept the lazy transcription segment iterator inside the lock so deferred inference is also serialized.
- Kept existing TTS serialization from Stage22; added a regression test for it.

## Validation

- `python server/run_tests.py`: PASS, 28/28
  - Speech Gateway: 9/9
  - Memory Gateway: 19/19
- `python -S -m compileall -q server`: PASS
- ZIP integrity: to be verified on final package.
- Backups: six original changed files saved under `backups/stage23-pre-change/`.

## Limitations and residual risk

- PostgreSQL and Qdrant do not share a distributed transaction. If Qdrant succeeds and PostgreSQL subsequently fails during commit, the two stores can still diverge. A durable outbox/reconciliation worker remains the correct next architectural step for multi-instance production operation.
- Live PostgreSQL/Qdrant integration and failure-injection tests against real services were not run.
- Live Faster-Whisper/Qwen3-TTS inference and throughput measurements were not run.
- Android SDK/NDK/Gradle are unavailable in this environment. Kotlin tests, APK build, ARM64 build, device inference, and offline Android E2E remain unverified.
- No server deployment, GitHub operation, merge, or DevAgent modification was performed.

## Decision

Stage23 is a tested server-side reliability increment, not a production deployment or APK release. Keep Stage22 as the rollback baseline.
