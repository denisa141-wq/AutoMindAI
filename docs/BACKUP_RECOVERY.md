# Backup and recovery core

Status: encrypted desktop backup foundation. New V3 snapshots use chunked AES-256-GCM payload encryption and HMAC-SHA-256 authenticated manifests. The reader retains support for authenticated V2 plaintext snapshots created by the previous release.

## Implemented

- Explicit caller-selected relative-file allowlists; absolute/traversal paths, duplicate entries and symbolic links are rejected.
- Backup destination must be outside the source root.
- New V3 snapshots encrypt every payload in independently authenticated 1 MiB AES-256-GCM chunks. Each chunk has a fresh 96-bit nonce; associated data binds the format, chunk index and plaintext length.
- Windows encryption uses CNG/BCrypt. Linux encryption uses OpenSSL EVP. Authentication failure aborts decryption and removes partial plaintext output.
- A per-snapshot encryption key is derived from the caller's 32-byte master key using HMAC-SHA-256 with a dedicated context label and the snapshot ID, so each snapshot has a distinct encryption key; the manifest HMAC uses the master key directly.
- The V3 manifest records the original relative path, plaintext byte size and SHA-256 digest, and is authenticated with HMAC-SHA-256 before parsing.
- Snapshot creation decrypts its own staged encrypted files and verifies their plaintext size and digest before publishing the snapshot.
- Restore authenticates the manifest, decrypts to a private staging tree, checks size and digest, then uses rollback-aware replacement.
- Authenticated V2 snapshots remain readable and restorable for backward compatibility.
- Snapshot listing verifies each snapshot. Retention pruning preserves at least one valid snapshot, skips invalid snapshots and defaults to dry-run in the core API. The desktop controller applies the configured keep-last count only after a new snapshot succeeds.
- The allowlisted change watcher reports created, modified and removed files. It polls metadata every two seconds and can force a full SHA-256 scan to detect content changes that preserve size and timestamp.
- The desktop UI supports source/backup folder selection, an explicit file allowlist, manual snapshot creation, verification, restore confirmation, automatic monitoring and configurable retention.
- Linux key and plaintext staging directories use owner-only permissions. Backup creation never deletes source files and does not modify ECU/firmware/calibration data.

## Key storage

PlatformBackupKeyStore creates or loads a random 32-byte master key. On Windows it uses DPAPI current-user protection; on Linux it creates an owner-only mode-0600 key file inside an owner-only mode-0700 directory and rejects group/world-readable key files and symlinks. secure_clear_key wipes a key vector when the caller is finished with it.

The desktop application stores the key under the per-user application configuration directory, never in the repository or backup directory. Windows DPAPI keys are bound to the current Windows user profile. Losing or changing that profile without exporting a recovery mechanism can make backups unrecoverable. The backup-key migration API now supports an authenticated encrypted export envelope using PBKDF2-HMAC-SHA-256 (600,000 iterations) and AES-256-GCM. Import requires a caller-supplied snapshot-authentication validator and stores the recovered key using the destination platform's native protection. Export files are created with owner-only permissions on POSIX. The desktop UI is not yet wired to these APIs. Coordinated snapshot-store key rotation is still not implemented. DPAPI keys are tied to the Windows user profile, while Linux keys are stored in a private local file. Copying either key file between devices is not a supported migration method.

## Operational limits and remaining work

- Automatic monitoring runs only while the desktop application is open. It uses a 1.5-second debounce after detected changes.
- The watcher uses file size and modification time between periodic full scans; a full SHA-256 scan runs once per minute while auto-backup is enabled.
- A deletion event is reported but does not automatically delete files from snapshots. If an allowlisted file is missing while another file changes, the attempted snapshot fails safely rather than silently creating a partial snapshot.
- The C++ encrypted key export/import API is implemented but not yet integrated into the desktop UI. The receiving device must authenticate at least one existing snapshot before persisting the imported key. The passphrase must be exchanged out-of-band; never send it in the same channel as the envelope.
- Coordinated key rotation and crash-recovery journaling are not implemented. Do not replace the active key or enable cross-device restore until rotation and recovery tests pass.
- Never copy raw keys over chat, email or an untrusted cloud folder.
- Encryption of legacy V2 snapshots is not performed; V2 remains authenticated but stored as plaintext.
- Windows crash/power-loss and physical-disk failure validation remain outstanding.

HMAC authenticates the manifest; AES-GCM encrypts new V3 payloads. This is not yet a full disaster-recovery or cross-device backup system. Cross-device restore must remain disabled until encrypted key provisioning and re-encryption-based rotation are implemented and tested.


## Verified snapshot-store re-encryption foundation

BackupManager::rekey_snapshot_store(destination_root, new_master_key) now provides a non-destructive staging operation. It first verifies every recognized source snapshot, rejects the entire operation if any snapshot is invalid, and writes a separate destination store while preserving snapshot IDs. Authenticated V2 plaintext payloads are upgraded to encrypted V3; V3 payloads are authenticated with the old key and re-encrypted with the new key. Every plaintext payload is checked against its original size and SHA-256 digest, and every destination snapshot is reopened and verified with the new key before success is returned. The original store is never modified by this API.

This is only the data-store re-encryption stage. It does not swap the active snapshot directory or platform-protected key, does not create a transaction journal, and must not be presented as complete key rotation. Cross-device restore remains disabled until the coordinated swap, durable journal, crash recovery, and fault-injection tests are implemented.


## Transaction journal foundation

The new BackupRotationJournalStore writes a versioned, HMAC-SHA-256 authenticated journal using the old master key. The journal records the transaction phase, active/staged/rollback snapshot-store paths, active/staged/rollback protected-key paths, and fingerprints for both keys. Journal updates use an exclusive temporary file, file flush, atomic replacement, and parent-directory flush on POSIX. The parser is size-bounded and rejects malformed records, invalid phases, non-sibling swap paths, wrong keys, and tampering.

This is a journal storage primitive only. It does not execute swaps or recover a partially completed transaction. Do not enable automatic key rotation or cross-device restore until the coordinator, recovery state machine, operation lock, and crash-injection tests are complete.
