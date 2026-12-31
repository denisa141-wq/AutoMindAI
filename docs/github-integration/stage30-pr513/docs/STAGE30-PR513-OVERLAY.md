# AutoMindAI Stage30 — Stage29 overlay on Qwen3 PR #513

**Prepared:** 2026-12-30
**Repository:** `denisa141-wq/AutoMindAI`
**Base branch:** `docs/android-qwen3-migration-gate`
**Verified PR #513 head:** `d54e8129c12361fee0062f9aac163c4d454cbb0c`
**Base `main` snapshot:** `c5998c46def33c18d51a2504e5a254b4308e21a2`

This is a local integration overlay, not a GitHub write operation. No branch, commit, PR, or remote ref was created or changed during preparation.

## Preservation policy

The overlay intentionally does **not** replace these PR #513 files:

- `android/app/src/main/java/com/automindai/MainActivity.kt` — updated by the guarded helper after the patch is applied.
- `android/app/src/main/java/com/automindai/ai/EmbeddedLlamaRuntime.kt`
- `android/app/src/main/java/com/automindai/ai/QwenModelDownload.kt`
- `android/app/src/main/java/com/automindai/ai/QwenChatPrompt.kt`
- `android/app/src/main/cpp/CMakeLists.txt`
- `android/app/src/main/cpp/automindai_llama_jni.cpp`
- Qwen3 prompt/model integrity tests changed by PR #513.

This preserves the Qwen3 JNI API alignment, ChatML escaping, model SHA-256 integrity verification, interrupted-install recovery and legacy model fallback from PR #513.

## Included overlay

- Stage24–26 server Memory Gateway durable PostgreSQL outbox, dead-letter diagnostics and bounded reconciliation script.
- Stage23 speech gateway and the client-side Faster-Whisper/Qwen3-TTS adapter.
- Stage27–29 Android SQLite queue, retry/backoff, quarantine, idempotent backfill and atomic delete/tombstone changes.
- WorkManager dispatcher and periodic scheduling with a network constraint.
- Android Keystore-protected speech and memory gateway tokens.
- Android permission `ACCESS_NETWORK_STATE`.
- Android release metadata `versionCode=4`, `versionName=0.4.0`.
- WorkManager `2.12.0`. The patch does not touch `android/app/build.gradle.kts`; a separate guarded helper updates version metadata and adds WorkManager while retaining whichever DocumentFile version is already present (`1.0.1` or `1.1.0`). This avoids conflicting with open PR #515.
- A dedicated server gateway CI workflow and light test-only dependency set.

## Apply procedure

Run this only in a local checkout of the Qwen3 PR branch; the helper checks the branch name and ancestry to the verified PR #513 head.

```bash
git checkout docs/android-qwen3-migration-gate
git status --short
# Ensure the checkout is at d54e8129... or a descendant of it.
git apply --3way patches/AutoMindAI-Stage30-PR513-Overlay.patch
python tools/integration/apply_stage29_gradle_overlay.py --repo-root .
python tools/integration/apply_stage29_mainactivity.py --repo-root .
# Stage all overlay paths so the manifest generator sees the merged tracked set.
git add -A
python tools/update_file_manifest.py
git add FILE_MANIFEST.txt
python tools/update_file_manifest.py --check
git diff --check
python server/run_tests.py
python -S -m compileall -q server
```

The Gradle helper validates the current version fields and preserves DocumentFile 1.0.1 or 1.1.0; it adds WorkManager 2.12.0 and creates a timestamped backup under `.local-backups/stage29-gradle/`. The MainActivity helper validates every insertion before writing, creates a timestamped backup of `MainActivity.kt` under `.local-backups/stage29-mainactivity/`, and refuses to modify the file if an expected anchor has drifted. Both helpers are idempotent.

## Open PR #515

PR #515 remains untouched remotely. The guarded Gradle helper accepts DocumentFile 1.0.1 or 1.1.0 and preserves the existing value, so the overlay can be applied whether PR #515 is still open or its dependency change has already reached the branch. It does not merge or replace PR #515. Its four Qt/Windows CI failures still require separate diagnosis; the Android checks observed for that PR were successful.

## Validation boundary

The local package was assembled against the GitHub `main` tree snapshot and compared with PR #513's changed-file list. The patch excludes every PR #513 changed path, including `FILE_MANIFEST.txt`, and also excludes `android/app/build.gradle.kts`; guarded helpers update the latter and `MainActivity.kt` after patch application. The manifest is deliberately regenerated after the overlay is applied so branch-specific PR #513 entries are preserved. The `MainActivity.kt` splice helper was exercised against the local main snapshot and its anchor shapes were checked against the PR #513 raw source. A full checkout of the PR branch could not be materialized in this environment because outbound GitHub DNS was unavailable to the container; therefore no claim is made that a full Gradle build, NDK build or full Android instrumentation run has passed for this combined candidate.

Before opening or updating a PR, run the full GitHub Actions matrix, including Android APK build, emulator instrumentation, Linux/Windows CMake/Qt and PostgreSQL/Qdrant integration. Also validate an ARM64 phone with network disabled and enabled. Do not merge to `main` until those checks and the Qwen3 device runtime gates pass.
