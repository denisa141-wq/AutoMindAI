# Android file-integrity protection

Status: first Android-local protection slice, implemented in Kotlin for app-private files (Android API 26+).

## Implemented
- Streaming SHA-256 file digests.
- Immutable, version-named backup snapshots; an existing snapshot is never overwritten.
- Versioned sidecar manifest with expected byte length and SHA-256 digest.
- Same-directory atomic publication; operation fails closed if atomic rename is unsupported.
- Source digest comparison before and after copying to detect concurrent source changes.
- Staging-file flush before publication.
- Verification before restore; restored bytes are staged, verified, then atomically replace the destination.
- Symbolic-link path rejection and snapshot-name validation.

## Security boundary and limitations
- The sidecar is a corruption-detection record, not a cryptographic signature. It detects accidental damage but does not stop an attacker who can replace both snapshot and manifest.
- The module can access only files available to the Android app. It cannot inspect arbitrary phone files without user-granted access.
- This Android snapshot format is not yet compatible with the desktop C++ encrypted V3 format. Cross-device restore and cloud sync remain disabled until a shared format, Android Keystore-backed key provisioning, authenticated manifests, and migration tests exist.
- Android Keystore integration and hardware-backed key availability are not claimed by this implementation.
- Android CI must build the APK and run JVM unit tests. Physical-device power-loss, storage-fault, API 26, and ABI validation remain separate release gates.
- The Android application currently has no NDK C++ target. This Kotlin implementation is not proof that the shared C++ core is built for ARM32/ARM64.

## Release gates
1. Run Gradle testDebugUnitTest and assembleDebug.
2. Exercise install, snapshot, verify, restore, low-storage, process-kill, and reboot flows on API 26 and a current Android release.
3. Add Android Keystore-backed authenticated manifests before treating snapshots as tamper-resistant.
4. Implement and test a versioned cross-platform backup container before enabling Windows-to-Android restore or cloud synchronization.
