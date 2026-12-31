# AutoMindAI Android 0.4.0 — Stage22 external FIXED review and safe merge

Date: 2026-12-30
Base: Stage21 working tree
Reviewed input: `AutoMindAI-0_4_0-FIXED.zip`

## Archive identity and integrity

- Input archive size: 22,712,567 bytes.
- SHA-256 calculated locally: `2911f9a01d3b77fbbeddd9e42178b3854f1ca21dcf8d2aefb40a6f4f79335996`.
- ZIP integrity: PASS; 1,661 entries, no corrupt member.
- Comparison against Stage21: 1 added file, 52 paths absent from FIXED, 15 changed paths. Most missing paths are historical reports/backups, but the missing Qwen presentation component and its tests are source/test regressions.

## Compatible improvements merged into Stage22

1. Memory embedding model is assigned to the shared field only after its output dimension is validated. This prevents other threads from observing a wrongly configured model.
2. Memory search uses Qdrant `query_points` and obtains note content from PostgreSQL, treating PostgreSQL as the source of truth instead of potentially stale Qdrant payloads.
3. Memory and speech bearer-token comparisons use encoded bytes to avoid `compare_digest` rejecting non-ASCII Python strings with a `TypeError`.
4. Speech transcription is dispatched through FastAPI's thread pool so CPU/model inference does not run on the event loop.
5. TTS inference is serialized with a dedicated lock to avoid concurrent generation on one model/device.
6. The JNI bridge additionally strips ChatML turn markers from user text as defense in depth. Stage21's portable Android-vs-host logging remains intact.

Original versions of the five server files were preserved in `backups/stage22-fixed-review/` before replacement.

## Rejected changes / regressions retained from Stage21

1. `EmbeddedLlamaRuntime.loadGguf` in FIXED removes the pinned Qwen SHA-256 verification immediately before native loading. A valid GGUF header and file size are not proof that the provisioned Qwen file still matches its pinned digest. Stage21's full verification gate is retained.
2. FIXED removes `hasPinnedIntegrity` and the successful-transfer state reconciliation helper. A completed DownloadManager row can therefore return a stale saved `READY` state even when the installed model is missing or fails verification. Stage21's state reconciliation and integrity helpers are retained.
3. FIXED replaces asynchronous/coalesced Qwen status refresh with synchronous `snapshot()` work in `MainActivity`. This can perform DownloadManager queries on the UI thread. Stage21's background refresh is retained.
4. FIXED removes `QwenDownloadPresentation.kt` and `QwenDownloadPresentationTest.kt`, undoing the extracted UI state mapping. Both Stage21 files are retained.
5. FIXED removes automatic detection of the bundled `third_party/llama.cpp` tree from CMake. With the source-dir argument unset, CMake falls back to FetchContent, which undermines the intended offline build. Stage21's vendored-source auto-detection is retained.
6. FIXED removes the host-only JNI include discovery and forces `android/log.h` into the native source. That breaks the previously validated host-side JNI smoke build. Stage21's conditional logging and host JNI include support are retained.
7. FIXED's `android/gradlew` is mode 0644. Stage21's executable mode 0755 is retained.

## Validation performed on Stage22

- `python server/run_tests.py`: PASS, 19/19 tests (Speech 7/7, Memory 12/12).
- `python -S -m compileall -q server`: PASS.
- JNI C++ syntax check with `-Wall -Wextra -Wpedantic`, JDK JNI headers, vendored llama.cpp headers: PASS.
- `android/gradlew` mode: 0755.
- Stage21's Qwen integrity helpers, asynchronous status refresh, CMake offline detection, and presentation tests remain present.

## Not verified

- Android Kotlin/JUnit tests and APK build: no Android SDK/NDK and no usable Gradle distribution in this environment.
- ARM64 native build, Android device load, actual GGUF inference, offline device E2E, microphone/STT/TTS device testing.
- Live PostgreSQL/Qdrant integration for the updated `query_points` search path. The unit test covers result reconciliation using test doubles; production service versions and data need integration testing.
- No server deployment, GitHub operation, merge, or DevAgent modification was performed.

## Decision

The FIXED archive contains useful server-side improvements, but it is not safe to adopt as a replacement for Stage21. Stage22 selectively merges the compatible server and JNI improvements while retaining Stage21's Android integrity, offline build, UI-thread, and test protections. This is a working candidate, not an APK release or server merge approval.
