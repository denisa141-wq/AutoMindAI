# AutoMindAI Android 0.4.0 — Stage 16 audit, inventory and targeted fixes

Date: 2026-12-29
Input: `AutoMindAI-0.4.0-STAGE15-PINNED-MODEL-INTEGRITY.zip`
Scope: extracted working copy only. No GitHub or remote server access.

## 1. Executive result

The archive is intact and contains the Android application, JNI/native runtime, vendored llama.cpp, speech and memory gateways, QA scripts, and development journals.

A concrete model-state bug was found and fixed: after a successful DownloadManager transfer, a stale cached `READY` value could survive even when the current installed model no longer passed the fast file/metadata check. A failed full SHA-256 verification also cleared the cache fields without changing the saved UI state. The UI could therefore continue to report the model as installed.

The fix now:
- changes the persisted model state to `FAILED` after a failed full integrity verification and records an actionable error;
- prevents a completed DownloadManager row from restoring stale `READY` when the installed model is not currently accepted;
- adds a regression test for the transfer-state resolution;
- preserves pre-change backups beside both modified files.

## 2. Inventory

- Android tree: 92 files.
- Server tree: 23 files (generated Python and pytest caches removed from the working copy).
- QA tools: 5 files.
- Vendored llama.cpp: 1301 files.
- Android unit tests: 117 `@Test` cases.
- Android instrumentation tests: 1 `@Test` case.
- Git metadata: absent from the archive; no reliable commit ancestry or merge state can be inferred.
- The pinned Qwen3 model file (639,446,688 bytes) is not included. The small `ggml-vocab-*.gguf` files under llama.cpp are tokenizer vocabulary assets, not the provisioned Qwen model.

### Android modules found in source

- UI/application lifecycle and chat orchestration.
- Embedded local model manager, GGUF policy, Qwen model provisioning and integrity verification.
- llama.cpp JNI bridge and CMake native target.
- Runtime/resource profile and workload controls.
- Local SQLite memory and remote semantic-memory client.
- Speech capture/STT gateway client, Qwen3-TTS playback and Android TTS fallback.
- Device federation, WebSocket and avatar relay.
- File storage/backup and ECU binary inspection.
- Android security/storage integration and QA instrumentation.

### Server modules found

- `speech_gateway`: FastAPI service, speech adapter and tests.
- `memory_gateway`: FastAPI service, embeddings adapter, persistence integrations and tests.
- `server/run_tests.py`: isolated gateway test runner.

## 3. Confirmed checks in this session

| Check | Result |
|---|---|
| Input ZIP integrity | PASS |
| Speech Gateway | 6/6 PASS |
| Memory Gateway | 9/9 PASS |
| Total server tests | 15/15 PASS |
| Python `compileall` for server | PASS |
| CMake configure using bundled llama.cpp | PASS |
| Static JNI/Kotlin method-name correspondence | PASS |
| ARM64 ABI configured | PASS |
| x86_64 ABI configured for emulator tests | PASS |
| Pinned SHA-256 format and pre-load check present | PASS |
| Stale READY state regression fix present | PASS |

The Python test process emitted a non-fatal environment startup warning from the sandbox's spreadsheet warmup hook. Pytest still completed with exit code 0 and all 15 gateway tests passed.

## 4. Targeted code changes

### `android/app/src/main/java/com/automindai/ai/QwenModelDownload.kt`

- `verifyInstalled()` now persists `STATE_FAILED` and a clear integrity error if the model fails the full digest verification; stale verification metadata is removed.
- Successful DownloadManager status no longer makes a stale saved `STATE_READY` authoritative when the model is not currently accepted.
- Added `stateAfterSuccessfulTransfer()` to keep the state transition explicit and testable.

### `android/app/src/test/java/com/automindai/ai/QwenModelDownloadTest.kt`

- Added regression test `completedDownloadDoesNotKeepReadyStateAfterModelVerificationFailure()` covering:
  - stale READY + no accepted model -> FAILED;
  - queued transfer -> remains QUEUED;
  - READY + accepted model -> READY.

Both original files have `.pre-stage16-state-fix.bak` backups. No other functional source files were changed.

## 5. Android/native status and blockers

- Android unit/instrumentation tests are present (117 unit + 1 instrumentation) but were not executed.
- Gradle, Kotlin compiler, Android SDK, NDK, `adb`, and `sdkmanager` are unavailable in this sandbox. Gradle wrapper cannot be treated as runnable without fetching its distribution; network access is not available here.
- CMake configuration succeeded against bundled llama.cpp.
- A fresh host native build was attempted but the execution environment interrupted it at its 60-second tool limit. This run is therefore NOT counted as a pass. The incoming Stage 15 journal reports a prior Linux host native build pass, but it was not independently reproduced in this run.
- Android `arm64-v8a` cross-build, APK packaging, JNI loading on Android, GGUF inference, device installation and thermal/RAM profiling remain unverified.
- No Qwen GGUF model is present in the archive, so real model loading/inference cannot be tested from this input.

## 6. Compatibility and safety notes

- The JNI entry points declared in `EmbeddedLlamaRuntime.kt` have corresponding native symbols in `automindai_llama_jni.cpp`.
- CMake auto-detects the bundled `third_party/llama.cpp` source and disables unrelated backends for the CPU-focused Android build.
- The Android Gradle configuration declares `arm64-v8a` and `x86_64`.
- The archive contains no `.git` directory. No merge, branch, remote synchronization or other Git operation was attempted.
- Existing backups and prior journals were retained. Only generated `__pycache__` and `.pytest_cache` directories were removed from the packaged working copy.

## 7. Remaining work

1. Run Android Gradle unit tests and instrumentation tests in an environment with the pinned Gradle distribution and Android SDK.
2. Build both configured Android ABIs with NDK `27.2.12479018`.
3. Inspect APK native library packaging and dependency closure.
4. Test the pinned Qwen model's SHA-256, native loading and real inference on an Android device.
5. Exercise download cancellation, interrupted installation, rollback, and corrupted-file recovery on device.
6. Run live STT, TTS, memory and offline end-to-end tests.
7. Update release readiness only after device and Android build evidence exists.

## 8. Release assessment

**Not release-ready.** Source inventory and server checks pass; one model-state bug was corrected. Android compilation, ARM64 build, APK installation, native inference and full device workflows are still unverified.

GitHub and the remote server were not accessed or modified.
