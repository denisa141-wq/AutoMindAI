# Local Android Runtime Hardening Integration — 2026-12-31

## Scope and base

- Integration base: `8946dc5392625bfc1ce54e713b5b42827bd712fe` (`main`).
- Work was assembled on `integration/android-runtime-hardening-20261231` after creating backup ref `backup/main-before-automerge-8946dc5`.
- The original main tree was clean before integration.
- No GitHub operation or Desktop Commander connection was used.

## Integrated changes

1. `AutoMindAIApplication` now implements `Configuration.Provider`. WorkManager receives the reserved JobScheduler ID range `10000..19999`, avoiding the app-owned `QwenModelInstallJobService.JOB_ID` (`7301`). Only the WorkManager initializer metadata is removed from AndroidX Startup; unrelated Startup initializers remain registered. A unit test guards the ID range.
2. Android launcher adaptive and round icons are added and declared in the manifest.
3. Explicit cloud-backup and device-transfer exclusions are added for app-private root, files, databases, shared preferences, and external app storage. Existing `android:allowBackup="false"` remains unchanged.
4. Intentional synchronous preference commits used to persist download/install state are documented and suppressed specifically for the related lint rule.
5. The Qwen model recovery tests use `Files.createTempDirectory` rather than the deprecated Kotlin `createTempDir` helper.
6. `FILE_MANIFEST.txt` was regenerated and validated.

## Verification

- `:app:verifyAndPublishDebugApkArtifact`: **BUILD SUCCESSFUL**.
- Android unit tests: **156 tests, 0 failures, 0 errors, 0 skipped**.
- Android Lint: **0 errors, 95 warnings** (remaining warnings are not hidden by a baseline).
- Native CMake build: `arm64-v8a` and `x86_64` completed.
- APK QA script: passed.
- `apksigner verify`: passed; APK Signature Scheme v2, one debug signer.
- Merged manifest inspection: `androidx.work.WorkManagerInitializer` removed while the shared AndroidX `InitializationProvider` and unrelated initializers remain.
- `git diff --cached --check`: passed.
- `python3 tools/update_file_manifest.py --check`: passed.

## Built artifact

- Package/version: `com.automindai`, `0.4.0`.
- min SDK / target SDK: `26 / 36`.
- ABIs: `arm64-v8a`, `x86_64`.
- Size: `12,887,894` bytes.
- SHA-256: `5b6e90240e615530e0bb513d8cfe62ba7944b36abc0b3ae1afbb904244fdca45`.
- Debug signer certificate SHA-256: `40eba90b0d26ecbc900acefaf5e5bcc9caa3f9383a9b68153ce0303b42288621`.
- Local artifact registry path: `/root/.local/share/automindai/build-artifacts/artifacts/android/debug-apk/0.4.0/5b6e90240e61-app-debug.apk`.
- Publication state: `current`; validation: `passed`.
- This is a **debuggable debug APK**, not a production-signed release.
- No ADB device was attached during verification; physical installation and on-device runtime behavior remain unverified.

## Conflict resolution and preserved work

- `sandbox/pr-513` remains intact and unmerged. It implements a Qwen3 0.6B migration, while current main has moved to the Qwen4 provider/workspace model path. The Qwen3 branch itself documents outstanding native/model/device validation gates. Merging it wholesale would introduce a conflicting model direction and is not justified by the available validation.
- The separate DevAgent checkout's three local commits (`805e75e`, `8b3c0ef`, `7e2f036`) were compared against the tracked `devagent/` subtree in AutoMindAI. The changed paths were byte-identical; the corresponding implementation/tests are already present in main, so no duplicate copy was made.
- The parallel Android checkout was left untouched. Compatible WorkManager, icon, backup-rule, and test-fixture improvements were reproduced in this integration branch. Its dependency-version upgrades and colour-resource deletions were excluded because they were unrelated to this gate and had not been independently validated.
- No existing release, build-registry record, other branch, or parallel worktree was deleted or reset.
