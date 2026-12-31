# AutoMindAI Android 0.4.0 — Stage 15: pinned model integrity enforcement

Date: 2026-12-29

## Change

- Added `QwenModelDownload.hasPinnedIntegrity(File)`: requires a readable regular file, the pinned byte length, and a fresh SHA-256 digest matching the pinned digest.
- Added `matchesIntegrity(...)` as a small testable size+digest primitive.
- `verifyInstalled()` now delegates the content check to the same pinned-integrity verifier.
- `EmbeddedLlamaRuntime.loadGguf()` now performs a full integrity check immediately before native loading whenever the provisioned Qwen filename is used. Cached length/mtime/preferences remain UI hints only and cannot authorize native model loading.
- Added a unit test proving that same-length content replacement fails digest verification.
- Backups created beside all three changed source/test files with `.pre-stage15-integrity-fix.bak` suffix.

## Verification

- Speech Gateway tests: 6/6 PASS.
- Memory Gateway tests: 9/9 PASS.
- Linux CMake native build: PASS; `ggml-base`, `ggml-cpu`, `ggml`, `llama`, and `automindai_native` built.
- Python QA scripts compile check: PASS.
- Android Gradle unit tests: NOT RUN. The Gradle wrapper attempted to fetch Gradle 9.9.4 and failed because `services.gradle.org` DNS/network access is unavailable in this environment.
- Android NDK build and on-device inference: NOT VERIFIED.

## Security note

The full SHA-256 check adds a sequential read of the approximately 610 MB pinned Qwen model immediately before native loading. This is intentionally performed on the model-loading worker path, not the UI thread. A successful check establishes byte-for-byte match with the pinned digest; it does not guarantee sufficient RAM or successful inference.
