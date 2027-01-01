# AutoMindAI Android 0.4.0 — phone build audit

Date: 2027-01-01 (UTC)
Worktree: `AutoMindAI-phone-build`
Branch: `integration/android-offline-first-20270101`

## Phone APK

- Artifact: `/mnt/workspace/builds/releases/AutoMindAI-0.4.0-arm64-debug.apk`
- Package: `com.automindai`
- Version: `0.4.0` (`versionCode=4`)
- SDK: `minSdk=26`, `targetSdk=36`, `compileSdk=37`
- ABI in this phone artifact: `arm64-v8a` only
- Size: `94,046,347` bytes
- SHA-256: `7d35aaaf731dc5db16c594a221e1e74f3b908ecf5a8c804fa094110a0d0b1803`
- APK signature: verified with APK Signature Scheme v2 (Android Debug certificate)
- The prior universal debug APK is preserved at `/mnt/workspace/builds/backups/automindai-20270101/AutoMindAI-0.4.0-universal-debug.apk` (106,239,247 bytes; SHA-256 `5b8eded645f8880edace335a699a82a34bf07b4d0ffc8877fee4c96ed669e1a0`).
- `app/build.gradle.kts` was restored after the arm64-only build; it retains `arm64-v8a` and `x86_64` filters for future universal/emulator builds.

## 3D avatar and renderers

- MHR LOD3 GLB: `android/app/src/main/assets/avatar/mhr_mobile_lod3.glb`
- GLB size: `15,871,712` bytes
- GLB SHA-256: `189f952ef9c7063295ba69f975988b65d71eaa7950a63ef753990f66780fd943`
- Structural contract: 126 bones and 117 morph targets; separate eye assemblies are in the GLB and the original face sculpt (nose/lips/ears/eyelid contours) is preserved. These eyes are calibrated prototype geometry, not production-photorealistic assets.
- Filament renderer and GLTF assets are included in the APK.
- Bevy Android preview library: `libautomindai_bevy_mhr_preview.so`, arm64 only.
- Bevy Release library size after `llvm-strip --strip-all`: `72,999,296` bytes.
- Bevy SHA-256: `77ed65a4fedb6d001d19c32ae0433f55931f2fac1e15874ad65aad6a1df1ac3b`
- ELF audit: AArch64 shared object; exports `android_main` and Android GameActivity initialization symbol; direct dependencies limited to Android system libraries (`libdl`, `liblog`, `libandroid`, `libm`, `libc`).
- The phone Bevy asset-contract test was corrected to locate the body mesh by its 117 morph targets rather than assuming it is `meshes[0]`; the eye assembly occupies the first mesh in LOD3.
- Rust Bevy tests: 6/6 passed (3 expression tests + 3 asset-contract tests).

## Verification

- Android unit tests: 172 passed, 0 failures, 0 errors, 0 skipped.
- Android Lint: 142 warnings, 0 errors.
- Python project tests: 862 passed and 128 subtests passed.
- Focused avatar/Android/Bevy contract checks: 13 passed.
- Gradle `:app:verifyAndPublishDebugApkArtifact`: BUILD SUCCESSFUL.
- Signature and APK metadata checked; GLB and arm64 native library were confirmed inside the archive.

## Local Qwen and DevAgent

- Local model: `qwen2.5-coder-1.5b-instruct-q4_k_m.gguf`
- Size: `1,117,320,768` bytes; SHA-256 `cc324af070c2ecbfd324a30884d2f951a7ff756aba85cb811a6ec436933bb046`.
- An authenticated loopback generation request to `127.0.0.1:11435` returned HTTP 200 and a valid Russian response. The model file is stored separately and is not embedded in the APK.
- DevAgent CTest subset: 28 passed, 2 skipped. The skips are due to unavailable host isolation primitives.
- DevAgent's local model proposal handler is review-only and does not apply patches or run commands from model output.
- A smoke-test proposal was manually rejected: it performed signed addition before checking bounds, which can invoke undefined behavior. It remains in the rejected proposal archive; the source file checksum is unchanged.
- Build/Test handler remains fail-closed/disabled on this host: Landlock support is unavailable, `bwrap` is not installed, and unprivileged user/mount namespaces are denied. Do not enable execution by bypassing this boundary.

## Runtime limitation

No Android device was attached to the server's `adb` bridge at audit time. Installation and actual Filament/Bevy rendering on the physical phone still require on-device validation. This is a debug-signed APK, not a Play Store release build.
