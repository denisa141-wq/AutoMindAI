# AutoMindAI Android 0.4.0 — Stage 17 code quality and performance optimization

Date: 2026-12-29
Input: Stage 16 working copy. GitHub and remote server were not accessed.

## Changes

### 1. MainActivity status polling moved off the UI thread

The activity refreshed Qwen DownloadManager status every second. The previous implementation called `QwenModelDownload.snapshot()` directly from the UI thread; this can query DownloadManager and perform file/preferences checks.

Changes:
- The snapshot and associated error lookup now run on the existing single-thread `modelLifecycleExecutor`.
- UI updates are posted back to the main looper.
- `AtomicBoolean` coalesces overlapping refresh requests so slow status checks do not build an unbounded queue.
- Worker exceptions release the coalescing flag; a failed check cannot permanently disable future refreshes.
- Existing one-second refresh cadence and UI text/state semantics are retained.

A pre-change backup was created:
`android/app/src/main/java/com/automindai/MainActivity.kt.pre-stage17-async-status.bak`

### 2. Build resource limits and caching

Added `android/gradle.properties`:
- Gradle heap capped at 2 GB with 768 MB metaspace.
- Worker count limited to 2 to avoid excessive concurrent memory use on constrained machines.
- Gradle parallel execution and build cache enabled.
- AndroidX and non-transitive R classes enabled.

These are conservative build-time settings; the Android build was not run in this environment.

### 3. Consistent source formatting

Added root `.editorconfig` with UTF-8, LF, final newline, spaces, four-space indentation and trailing-whitespace cleanup.

### 4. Previous integrity fix preserved

Stage 16's Qwen model state/integrity fix remains present. Both Stage 16 source backups remain in the project.

## Verification

- Speech Gateway: 6/6 PASS.
- Memory Gateway: 9/9 PASS.
- Total server tests: 15/15 PASS.
- Python `compileall`: PASS.
- CMake configuration with bundled llama.cpp: PASS (reconfirmed in this session).
- Stage 17 static checks: 9/9 PASS.
- No unused imports found in the two reviewed main Kotlin files.
- No trailing whitespace found in the modified Kotlin files and added configuration files.

The Python runtime emits a non-fatal sandbox spreadsheet warmup warning at interpreter startup. The test runner exits 0 and both suites pass.

## Remaining verification limits

- Android Gradle/Kotlin compilation and Android unit tests were not run because Gradle and Kotlin compiler are unavailable.
- Android SDK/NDK are unavailable; `arm64-v8a` build and APK packaging are not verified.
- A previous host native build attempt was interrupted by the sandbox execution limit; it is not counted as a pass.
- No device/emulator is available for JNI, local GGUF inference, voice, thermal or memory profiling.
- Full extraction of the 60 KB `MainActivity` into smaller lifecycle/UI components is deferred: it changes many cross-module callbacks and should be done with Android compilation and regression tests available, not as an unverified bulk rewrite.

## Release status

Source-level performance improvement and configuration work completed. Server tests remain green. Android build and device validation remain blockers for release readiness.

No GitHub push, merge, remote deployment or APK release was performed.
