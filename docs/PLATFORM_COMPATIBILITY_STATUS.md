# AutoMindAI platform compatibility status

This document separates implemented build targets from runtime compatibility claims.

| Platform | Architecture | Current evidence | Status |
|---|---|---|---|
| Windows 10/11 | x64 | Existing MSVC x64 CI job | Build-tested when CI passes |
| Windows 10/11 | x86 | New Win32 core CI job | Build-tested when CI passes |
| Windows 7 | x86/x64 | No legacy OS runner or runtime test in current CI | Not yet verified |
| Windows 8/8.1 | x86/x64 | No runtime test in current CI | Not yet verified |
| Android API 26+ | Kotlin app | Gradle APK build and JVM tests | Build-tested when CI passes |
| Android | arm64-v8a / armeabi-v7a | No NDK native target or ABI-specific APK split | Native ABI support not claimed |

## Component boundaries
- Portable C++ core and encrypted backup engine are distinct from the optional Qt 6 desktop UI.
- Qt 6 desktop builds must not be represented as Windows 7 compatible; Qt 6 has a newer Windows baseline.
- The Win32 CI job verifies a 32-bit build on a modern Windows runner. It does not prove runtime compatibility with Windows 7.
- Windows 7 requires a pinned legacy compiler/runtime, API audit, and tests on Windows 7 x86 and x64 VMs. Newer hardware inventory and .NET worker targets must remain capability-gated.
- The Android app currently uses Kotlin and has no configured CMake/NDK target. ARM ABI support must be claimed only after native libraries are built and the APK is inspected and tested on matching devices.
- Android Keystore HMAC code is compiled in the Android app; JVM unit tests use an injected test authenticator and do not validate device Keystore behavior.
- Android API 26 is the declared minimum. Raising it requires an explicit product decision.

## Required release matrix
1. Windows x64 modern OS: build, CTest, backup/restore and fault-injection tests.
2. Windows x86 modern OS: build and CTest.
3. Windows 7 x86/x64: runtime tests in legacy VMs after selecting a compatible toolchain.
4. Windows 8/8.1 x86/x64: runtime tests if retained as release targets.
5. Android API 26 and current API: install, snapshot, verify, restore, process death, reboot, and low-storage tests.
6. Android arm64-v8a and armeabi-v7a: only after native ABI artifacts exist; inspect APK contents and run on matching devices.

No platform is release-supported solely because its source code compiles.
