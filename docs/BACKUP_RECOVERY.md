# Backup and recovery core

Status: encrypted snapshot foundation. New snapshots use chunked AES-256-GCM payload encryption and HMAC-SHA-256 authenticated manifests. The reader retains support for authenticated V2 plaintext snapshots created by the previous release.

## Implemented

- Explicit caller-selected relative-file allowlists; absolute/traversal paths, duplicate entries and symbolic links are rejected.
- Backup destination must be outside the source root.
- New V3 snapshots encrypt every payload in independently authenticated 1 MiB AES-256-GCM chunks. Each chunk has a fresh 96-bit nonce; associated data binds the format, chunk index and plaintext length.
- Windows encryption uses CNG/BCrypt. Linux encryption uses OpenSSL EVP. Authentication failure aborts decryption and removes partial plaintext output.
- A per-snapshot encryption key is derived from the caller's 32-byte master key using HMAC-SHA-256 with a dedicated context label; the manifest HMAC uses the master key directly.
- The V3 manifest records the original relative path, plaintext byte size and SHA-256 digest, and is authenticated with HMAC-SHA-256 before parsing.
- Snapshot creation decrypts its own staged encrypted files and verifies their plaintext size and digest before publishing the snapshot.
- Restore authenticates the manifest, decrypts to a staging tree, checks size and digest, then uses rollback-aware replacement.
- Authenticated V2 snapshots remain readable and restorable for backward compatibility.
- Snapshot creation never deletes source files and does not modify ECU/firmware/calibration data.

## Key storage

PlatformBackupKeyStore creates or loads a random 32-byte master key. On Windows it uses DPAPI current-user protection; on Linux it creates an owner-only mode-0600 key file and rejects group/world-readable key files and symlinks. secure_clear_key wipes a key vector when the caller is finished with it.

The application must keep the key file in a private per-user application-data directory, never in the repository or inside the backup directory. Windows DPAPI keys are bound to the current Windows user profile. Losing or changing that profile without exporting a recovery mechanism can make backups unrecoverable. A future key export/rotation workflow is required before cross-device restore is supported.

## Not yet implemented

- User-facing key recovery/export/rotation and multi-device key provisioning.
- Retention policies and scheduled pruning.
- Automatic file watching and UI-triggered backup scheduling.
- Recovery UI and restore confirmation flow.
- Encryption of legacy V2 snapshots; they remain authenticated but stored as plaintext.
- Windows crash/power-loss and physical-disk failure validation.

HMAC authenticates the manifest; AES-GCM encrypts the new V3 payloads. This is not yet a complete unattended backup product.
