# Android build and APK verification

## Supported build environment

The reproducible CI build runs on GitHub Actions `ubuntu-24.04` (Linux x86_64).
The repository includes a Gradle Wrapper pinned to Gradle 9.9.4.

Required toolchain:

- JDK 17
- Gradle 9.9.4 (provided by the checked-in wrapper)
- Android SDK Platform 37
- Android Build Tools 37.0.0
- Android NDK 27.2.12479018 (declared by the app module)
- CMake 3.22.1 (declared by the native build)

Gradle/AGP may provision the declared NDK and CMake through the Android SDK
manager when they are not already installed. CI must fail rather than report a
successful APK build if provisioning or native compilation fails.

## CI build

The authoritative APK build is workflow
[`Android APK`](../.github/workflows/android-apk.yml).

It performs, in order:

1. Set up JDK 17 and Gradle 9.9.4.
2. Install Android SDK Platform 37 and Build Tools 37.0.0.
3. Run Android/QML theme-token parity validation.
4. Run `./gradlew --no-daemon :app:testDebugUnitTest`.
5. Run `./gradlew --no-daemon :app:assembleDebug`.
6. Upload `android/app/build/outputs/apk/debug/app-debug.apk` as
   `AutoMindAI-Android-debug`.

A successful unit-test step alone is not an APK build. The artifact upload step
must also succeed before the CI workflow is considered complete.

## Local Linux build

Install the toolchain above, set `JAVA_HOME` to a JDK 17 installation and
`ANDROID_HOME` / `ANDROID_SDK_ROOT` to the Android SDK root. Ensure the SDK
command-line tools and platform-tools are on `PATH`. Then run:

```sh
cd android
./gradlew --no-daemon :app:testDebugUnitTest
./gradlew --no-daemon :app:assembleDebug
```

The generated APK is at:

```
android/app/build/outputs/apk/debug/app-debug.apk
```

For local builds, `android/local.properties` may be used to set the machine's
`sdk.dir`. This file is intentionally ignored by Git and must not be committed.

## Termux / Android ARM64 host

A Termux ARM64 shell is useful for Git operations, source inspection and
editing. It is not the authoritative build host for this project: the Android
SDK command-line tools, NDK host tools and CMake packages must match the host
architecture. Use the GitHub Actions Linux x86_64 runner for the reproducible
native APK build.

## Runtime verification boundary

CI compilation and emulator instrumentation do not prove operation on every
physical Android device. Record physical-device installation, microphone,
audio playback, network permissions and native inference checks separately.
Unreal Engine 5.6 Editor Runtime is outside this Android Gradle APK workflow.
