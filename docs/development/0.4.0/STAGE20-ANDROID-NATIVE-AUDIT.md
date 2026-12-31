# AutoMindAI Android 0.4.0 — Stage 20 Native and Runtime Audit

Date: 2026-12-30
Base: Stage19 working tree (Stage18 source + Stage19 guarded changes)

## Scope

This pass reviewed the Android Qwen3 provisioning path, model admission policy, embedded llama.cpp JNI bridge, federation transport constraints, and lifecycle cleanup. It did not modify application runtime code. No unverified Kotlin or Android changes were introduced without an Android toolchain.

## Findings

1. **Model provisioning integrity:** the downloader pins an exact model byte count and SHA-256, copies the DownloadManager artifact into app-private storage, stages the model and identity marker, preserves previous files, and contains recovery logic for interrupted replacement. The native Kotlin load path re-hashes the pinned Qwen file immediately before native loading; the fast metadata check is not the final trust decision.
2. **READY semantics:** READY means the installed file passed the pinned size/hash verification. It does not prove that llama.cpp loaded the model or completed inference on the current device.
3. **Memory admission:** `AndroidLocalModelPolicy` requires at least 1536 MB free RAM and reserves part of its effective budget for runtime overhead. With the pinned 639,446,688-byte model, the current budget formula effectively needs about 2880 MB free RAM and an adequate runtime profile budget before the model is admitted. Devices below this threshold intentionally use fallback backends.
4. **JNI boundary:** the bridge validates the GGUF magic, bounds thread/context/token/prompt inputs, serializes native model/context operations behind a mutex, and releases model/context/batch/sampler resources on the reviewed paths. Host x86_64 JNI load/version/unload smoke validation passed in Stage19. This is not an Android ARM64 or inference test.
5. **Federation transport:** Device Gateway routes require trusted/healthy WSS endpoints and a valid device identity; the app's cleartext network exception is restricted to `127.0.0.1` and `localhost` for local inference endpoints. No external cleartext exception was added.
6. **Inference scope:** the current JNI interface is bounded, synchronous, single-turn generation. It does not yet provide token streaming, generation cancellation, multi-turn conversation state, or tool routing. Those capabilities should not be advertised as complete.
7. **Lifecycle:** Activity-owned executors are shut down during Activity destruction; the application-scoped federation runtime intentionally lives for the process lifetime. Android process/device lifecycle behavior still requires instrumentation testing.

## Validation carried forward from Stage19

- Source ZIP integrity: passed.
- Server Python tests: 15/15 passed (Speech Gateway 6/6; Memory Gateway 9/9).
- Python compileall for `server`: passed.
- Host CMake build of `automindai_native` against the bundled llama.cpp source: passed.
- Host shared-library dependency inspection: resolved.
- JNI exports checked: nativeGenerate, nativeLoadModel, nativeUnloadModel, nativeVersion.
- Host Java JNI load/version/unload smoke test: passed.
- Stage18 source-only patch reverse check: passed; stale audit-document hunk was intentionally not applied because the archive contained a newer audit report.

## Outstanding release gates

- Android SDK and NDK are not installed in the current build environment.
- Gradle distribution retrieval was blocked by DNS (`services.gradle.org` could not be resolved); no cached complete distribution was available.
- Android Kotlin/JUnit tests and instrumentation tests have not been run.
- No Android ARM64/x86_64 NDK build, APK assembly, device installation, real GGUF load, local inference, offline end-to-end, or voice-device test has been confirmed.
- The Stage18 archive has no Git metadata; current remote/server branch and other-agent changes have not been compared. This package is not approved for merge or deployment.

## Decision

No additional runtime code change was made in Stage20. The verified Stage19 implementation remains the working baseline. Do not mark Android 0.4.0 release-ready or publish an APK until the outstanding Android toolchain, device, and integration gates pass.
