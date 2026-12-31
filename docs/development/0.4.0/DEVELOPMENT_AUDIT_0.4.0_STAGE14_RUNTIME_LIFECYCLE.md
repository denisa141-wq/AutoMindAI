# AutoMindAI Android 0.4.0 — Stage 14 Runtime Lifecycle Audit

Date: 2026-12-29
Scope: static audit of Android embedded-model manager, model provisioning, inference dispatch, runtime workload controller, hardware monitor, manifest declarations, and available automated test setup.

## Findings

### Confirmed by source inspection

- Embedded inference is serialized by a dedicated single-thread executor with a bounded queue (4 pending tasks).
- Hardware-profile updates are coalesced to the newest pending snapshot rather than accumulating stale telemetry.
- Model lifecycle close/unload uses a separate executor so it is not blocked by inference queue saturation; the manager itself serializes state transitions.
- The model download uses Android DownloadManager over Wi-Fi only, disallows roaming, stages the downloaded file, verifies exact byte count and SHA-256, and preserves the previous model/identity pair for rollback.
- Model installation runs in a JobService after DownloadManager completion; UI status explicitly distinguishes installation from confirmed on-device inference.
- The runtime workload controller bounds interactive queue depth and limits parallelism to 1–2 workers according to the active profile.
- The hardware monitor coalesces events, uses a bounded worker queue, polls thermal state at 10-second intervals only while started, and unregisters listeners on stop/close.
- The manifest keeps the download receiver non-exported and protects the install service with BIND_JOB_SERVICE.

### Integrity caveat

`QwenModelDownload.isInstalled()` uses a cached identity marker plus file length and last-modified metadata. A same-size file replacement that also preserves the timestamp could evade this fast check until `verifyInstalled()` performs a full SHA-256. The full verification exists and runs off the UI thread when the fast check fails, but the fast path is not a cryptographic proof against an adversary able to alter app-private files and preserve metadata. Treat this as a hardening item; no source behavior was changed in this stage because changing startup model admission requires an asynchronous state transition and regression tests on Android.

### Validation limits

- Android Gradle tests could not run. `./gradlew --version` attempted to fetch Gradle 9.9.4 and failed with `UnknownHostException: services.gradle.org`.
- Android SDK/NDK are not installed in this environment; no APK, Android ABI build, emulator, or physical-device inference test is claimed.
- Source inspection is not a substitute for instrumentation tests or device-level lifecycle validation.

## Stage result

Static runtime lifecycle audit completed. No code changes made. Integrity caveat recorded for a dedicated follow-up fix. GitHub was not accessed or modified.
