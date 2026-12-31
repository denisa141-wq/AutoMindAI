# AutoMindAI Android compatibility baseline

## Minimum operating system

- Minimum supported OS: Android 8.0 Oreo, API level 26.
- Android 8.1 (API 27) and later releases are supported, subject to device hardware and vendor restrictions.
- The app must declare minSdkVersion 26. A higher minSdkVersion is a release blocker unless the project owner explicitly changes this requirement.

## Compatibility rules

- Compile/target SDK may advance independently of minSdkVersion. Raising targetSdkVersion must not silently raise the minimum supported Android version.
- Every third-party Android library must be checked for its own minSdkVersion, native ABI coverage, and transitive dependency requirements before adoption.
- Calls to APIs introduced after API 26 must be guarded by SDK-level checks and have a working API-26 fallback.
- Android Keystore is the preferred location for device private keys and refresh credentials. Do not store secrets in plain preferences, logs, or exported files.
- Network synchronization uses validated HTTPS/TLS. Certificate validation must never be disabled as a compatibility workaround.
- The planned local SQLite outbox/inbox must continue accepting diagnostic and knowledge events while offline. Background scheduling must comply with Android 8 background-execution limits; foreground work must be visible to the user when required by platform policy.
- Use app-private storage and Android's supported file-selection/sharing mechanisms. Do not assume unrestricted access to shared storage.
- Support arm64-v8a. Add armeabi-v7a when the selected native dependencies and build pipeline can produce and test it; do not claim support for an ABI that is not shipped.
- The Kotlin hardware probe reports CPU cores, total/available RAM, battery-saver/power state, thermal state when available, and whether Android advertises OpenGL ES 3.0 or newer. Dedicated VRAM is not exposed by this probe and remains unknown.
- OpenGL ES graphics capability is separate from AI GPU-compute capability. The probe deliberately reports GPU compute unavailable until a supported inference backend is installed and initialized.
- `MainActivity` collects the Kotlin hardware snapshot asynchronously at startup, evaluates it with the Android-side `selectAndroidRuntimeProfile()` adapter, and displays the resulting profile in the hardware monitor. This is a Kotlin policy mirror, not a JNI/native C++ bridge, and the displayed profile is not yet enforced by the avatar renderer, inference runtime, or background scheduler. Do not claim end-to-end adaptive runtime behavior on Android until those consumers are connected and device-tested.
- The portable runtime policy selects Minimal, Balanced or High mode. Minimal mode uses a 2D avatar, cloud-preferred inference, one heavy task at a time and no local model memory allocation. Balanced mode permits 3D only when display graphics capability is detected; inference acceleration requires a separately validated compute backend. High mode permits local-first inference only when RAM, CPU and AI compute thresholds are met.
- The current Android app collects this snapshot once during startup; it does not yet subscribe to memory-pressure, battery-saver, power-connection, or thermal-state changes. A future runtime monitor must re-evaluate the profile on those events and apply the resulting limits to actual workloads. The policy adapter itself marks heavy background work unavailable and requests reduced animation under battery or thermal pressure, but those outputs are currently diagnostic/UI data.
- The diagnostic and sync functions must remain usable when the device cannot render the 3D avatar. Use a lightweight 2D/status fallback and capability-gate 3D features.

## Build toolchain baseline

The current CI migration uses Android Gradle Plugin 9.5.3, Gradle 9.9.4, AGP built-in Kotlin, JDK 17, compileSdk 37 / targetSdk 36, and Android SDK Build Tools 37.0.0. API 37 is published as SDK platform `android-37.0`; the Gradle DSL therefore pins `compileSdk.version = release(37) { minorApiLevel = 0 }` to avoid resolving the nonexistent `android-37` directory. The HTTP client is OkHttp 5.5.1; this release requires compileSdk 37 or newer. The minimum supported OS remains API 26. The separate Kotlin Android plugin and unsupported KGP override are removed; Java/Kotlin bytecode target remains 17. These build-tool updates do not change the app's minimum supported Android version (API 26).

## Required validation matrix

1. Android API 26 emulator or physical device: install, first launch, permissions, pairing, offline queue, reconnect and sync.
2. Android API 27 device/emulator: regression coverage.
3. Current supported Android release: target-SDK and background-work regression coverage.
4. At least one arm64-v8a device. If armeabi-v7a is shipped, test that ABI separately.
5. Upgrade test from the previous app release without losing the local sync journal.
6. Reboot and process-death tests: queued events survive and resume safely.
7. Network interruption, captive portal, expired credentials, revoked device and low-storage tests.

## Release gate

A release is not Android-8-compatible solely because it compiles. The API-26 install and core workflow tests above must pass on an emulator or physical device. Any incompatible dependency must be replaced, pinned to a compatible version, or isolated behind an optional feature with a fallback.
