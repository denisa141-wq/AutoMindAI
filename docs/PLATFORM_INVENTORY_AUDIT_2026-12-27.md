# AutoMindAI — platform inventory and server audit
Date: 2026-12-27
Host: automindai / Ubuntu 24.04.5 LTS / x86_64

## Scope and safety
- GitHub is treated as unavailable. No network Git fetch/push/PR/merge was attempted.
- Main repo: /home/ubuntu/AutoMindAI. DevAgent repo: /home/ubuntu/AutoMindAI-DevAgent.
- AutoMindAI work branch: codex/automindai-fix. The main branch pointer was not changed.
- Existing modified/untracked work was preserved. Backups: /home/ubuntu/AutoMindAI-backups/pre-audit-20261227-044400.patch, pre-audit-untracked-20261227-044400.tar.gz, pre-mingw-warning-cleanup-20261227-052000.patch and its untracked tar.
- DevAgent files were not edited in this audit; a separate DevAgent build/test session was observed on the server.

## Server resources and tools
- 2 vCPU; 952 MiB RAM; 2 GiB swap; 45 GiB root volume, about 16 GiB free at audit start.
- GCC/G++ 13.3; CMake 3.28.3; Ninja 1.11.1; Git 2.43.
- Python 3.12.3; Node 24.24; OpenJDK/Javac 17.0.21.
- Android SDK at /home/ubuntu/android-sdk: API 35 and 37; Build Tools 35.0.1/37.0.0; NDK 27.2.12479018; emulator 37.3.10; external CMake 3.22.1.
- Android Gradle Wrapper 9.9.4; ABI arm64-v8a and x86_64; minSdk 26, targetSdk 36, compileSdk 37.
- Blender 5.3.1.
- MinGW-w64 GCC 13-posix x86_64 cross-toolchain.
- Missing: Qt 6/qmake, Clang, Rust/Cargo, Go, .NET SDK, UnrealEditor, Wine. Docker/Podman, CUDA/TensorRT and Vulkan runtime were not confirmed.
- Qt6_DIR=NOTFOUND; desktop Qt GUI target is disabled in this server configuration. HardwareSensorWorker.csproj exists, but .NET SDK is absent.
- ANDROID_HOME/ANDROID_SDK_ROOT in .bashrc and .profile were corrected to /home/ubuntu/android-sdk; backups of both dotfiles were saved. The previous .local SDK was only a partial build-tools SDK and lacked emulator/system-images.

## Platform inventory and verification
- Linux x86_64: C++20/CMake core built. After the warning cleanup, 86 build/link steps completed. Full CTest: 101/101 passed, 0 failures; exit code 0. git diff --check passed.
- Android: forced compileDebugKotlin succeeded. Gradle testDebugUnitTest succeeded: 102 tests, 0 failures/errors/skips. assembleDebug succeeded, exit code 0. APK: android/app/build/outputs/apk/debug/app-debug.apk; ZIP integrity and apksigner verification passed.
- Android emulator: AVD AutoMindAI_API35 and KVM are present. KVM version 12 works via sg kvm. Emulator started but stayed ADB-offline after 2m42s; host swap use rose to about 1.1 GiB. Emulator was stopped to protect the 952 MiB host. No instrumentation/device test is claimed.
- Windows x64: MinGW CMake cross-configuration and build succeeded for automind_windows_hardware, automind_core and automindai. Output is PE32+ x86-64. After adding MinGW static runtime link flags, automindai.exe is about 3.07 MB and imports only KERNEL32.dll and msvcrt.dll; MinGW runtime DLL dependencies are eliminated. MSVC/Windows SDK and actual Windows runtime were not tested.
- Windows warning cleanup: MSVC-only pragma link directives are guarded by _MSC_VER; Unix-only APSDS framing helpers are compiled only on Unix targets. Linux CTest and MinGW rebuild passed after these changes.
- Windows feature gap: DevAgent APSDS client currently uses Unix-domain sockets and returns Unsupported on Windows. A named-pipe transport is still required for Windows runtime parity.
- Unreal Engine: plugin and sample .uproject exist. UE 5.6 Editor runtime was skipped as instructed; it was not run and is not marked passed. UnrealEditor/toolchain is not installed on this host.
- Blender/MHR: Blender 5.3.1 is available. This audit did not modify skeleton, bind pose, geometry or Skin Weights.
- macOS/iOS: no Xcode or Apple SDK on this Linux host; native builds unavailable.
- Web: no standalone web app/package manifest was found in the inspected project tree.
- .NET worker: project source exists; build unavailable until .NET SDK is installed.

## Remaining platform work
1. Add and test Windows named-pipe transport for APSDS.
2. Run Android instrumentation tests on a larger-memory host or a smaller AVD image; current server cannot reliably boot API 35 within its RAM budget.
3. Validate MSVC/Windows SDK on a Windows runner or physical Windows host.
4. Install/enable Qt 6 and .NET SDK only when their GUI/worker targets are scheduled.
5. Unreal 5.6 native editor/runtime, macOS/iOS builds and real hardware tests remain external-host checks.
6. Keep all future work local; do not reset existing worktree changes or use network Git operations.
