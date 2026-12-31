# AutoMindAI Android 0.4.0 — Stage 18: Qwen presentation extraction

## Changes
- Extracted Qwen download-state wording and button policy from `MainActivity` into the pure presentation mapper `ai/QwenDownloadPresentation`.
- Kept DownloadManager polling, worker scheduling, Activity lifecycle, and model-integrity verification unchanged.
- Added `QwenDownloadPresentationTest` coverage for READY, QUEUED, FAILED, CANCELLED, and unknown states.
- Created a byte-for-byte pre-change backup of `MainActivity.kt`.

## Verification
- Static source checks: 7/7 passed.
- Speech Gateway tests: 6/6 passed.
- Memory Gateway tests: 9/9 passed (with the service directory on `PYTHONPATH`).
- Python `compileall`: exit code 0.
- Android/Kotlin unit tests were not run: the Gradle wrapper distribution is not cached and Android SDK/Kotlin build environment is unavailable in this sandbox.
- APK, ARM64 native build, JNI loading, and on-device inference are not verified.

## Scope and limitations
This is a deliberately narrow extraction. The larger `MainActivity` still owns UI construction, speech, federation, model lifecycle, and navigation. Splitting those responsibilities safely requires Android compilation and regression testing, so no broad lifecycle refactor was attempted here.

The source archive has no `.git` metadata, and GitHub/Desktop Commander quotas are exhausted. The latest remote shared version and other agents' changes could not be checked. No remote repository, server, or release artifact was modified.
