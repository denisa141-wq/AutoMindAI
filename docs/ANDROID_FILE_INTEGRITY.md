# Android file-integrity protection

Status: Android-local authenticated snapshots for app-private files (Android API 26+).

## Implemented
- Streaming SHA-256 payload digests.
- Immutable, version-named backup snapshots; an existing snapshot is never overwritten.
- Version 2 sidecar manifest authenticated with HMAC-SHA256 using an app-specific Android Keystore key.
- Constant-time authentication-tag comparison via MessageDigest.isEqual.
- Same-directory atomic publication; operation fails closed if atomic rename is unsupported.
- Source digest comparison before and after copying to detect concurrent source changes.
- Staging-file flush before publication.
- Verification of both manifest authentication and payload digest before restore; restored bytes are staged, verified, then atomically replace the destination.
- Symbolic-link path rejection and snapshot-name validation.
- JVM tests use a deterministic test authenticator; Android Keystore behavior still requires device/instrumentation validation.

## Security boundary and limitations
- HMAC prevents undetected manifest replacement when the attacker cannot access the app's Android Keystore key. It is not a defense against a compromised/rooted device or code executing with the app's privileges.
- Keys are app-install scoped. Clearing app data, uninstalling, key invalidation, or device migration can make old manifests unverifiable. Export/migration requires a separately designed authenticated key-transfer/recovery mechanism; do not silently regenerate a missing key and accept old backups.
- Android Keystore hardware backing is device-dependent and is not guaranteed by this implementation.
- The module can access only files available to the Android app. It cannot inspect arbitrary phone files without user-granted access.
- This Android snapshot format is not yet compatible with the desktop C++ encrypted V3 format. Cross-device restore and cloud sync remain disabled until a shared container, key provisioning, and migration tests exist.
- Physical-device power-loss, storage-fault, API 26, and ABI validation remain separate release gates.
- The Android application currently has no NDK C++ target. This Kotlin implementation is not proof that the shared C++ core is built for ARM32/ARM64.

## Release gates
1. Run Gradle testDebugUnitTest and assembleDebug.
2. Exercise install, snapshot, verify, restore, low-storage, process-kill, reboot, app-data-clear, and key-loss flows on API 26 and a current Android release.
3. Validate Android Keystore HMAC creation and verification on physical devices; record whether keys are hardware-backed when the device exposes that information.
4. Implement and test a versioned cross-platform backup container before enabling Windows-to-Android restore or cloud synchronization.
