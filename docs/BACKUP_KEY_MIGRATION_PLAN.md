# Backup key migration and rotation

Status: **not implemented; cross-device restore remains disabled**.

The current key store protects a 32-byte master key with Windows DPAPI (current-user scope) or a private Linux key file. Raw key files must never be copied between devices. The snapshot format derives per-snapshot AES-256-GCM keys from the master key and authenticates manifests with HMAC-SHA-256.

## Required encrypted export/import protocol

1. Export is an explicit user action and requires re-authentication. Never export automatically during sync.
2. Generate a random 256-bit transfer key, or derive one from a user-supplied high-entropy passphrase using a memory-hard KDF (Argon2id preferred; PBKDF2-HMAC-SHA-256 only as a documented compatibility fallback with a high iteration count).
3. Encrypt the 32-byte master key using authenticated encryption (AES-256-GCM). The envelope must contain a versioned magic value, KDF identifier and parameters, random salt, unique nonce, ciphertext, and authentication tag.
4. Bind the envelope version and KDF parameters as authenticated associated data. Reject unknown versions, weak KDF parameters, truncated envelopes, oversized inputs, and authentication failures.
5. Import decrypts into locked/short-lived memory, verifies the exact key length, and stores the key using the destination platform's native protection. Never persist the passphrase or plaintext key.
6. Verify import by authenticating at least one selected snapshot before enabling restore. Do not silently overwrite an existing destination key.

## Required rotation protocol

1. Acquire an exclusive backup-store lock and stop the change watcher.
2. Verify every snapshot using the old key. Abort without modifying the source store if any snapshot is invalid or unreadable.
3. Decrypt and re-encrypt all snapshots into a new staging directory using a newly generated master key. Preserve snapshot IDs and file metadata; regenerate authenticated manifests.
4. Verify every staged snapshot with the new key and compare every restored file's size and SHA-256 digest with the original manifest.
5. Flush staged files and directory metadata. Keep the old key and original store intact until verification succeeds.
6. Atomically switch the snapshot directory and key store where the filesystem permits. Otherwise use a journaled two-phase swap with crash recovery and rollback.
7. Re-open and verify the new store after the swap. Only then mark rotation successful and securely remove obsolete staging material. Retain a protected rollback copy until the next successful backup.

## Acceptance tests required before enabling migration

- Wrong passphrase, altered envelope, wrong tag, truncated file, oversized parameters, and unsupported version all fail closed.
- Export/import round-trip on Windows-to-Windows, Linux-to-Linux, and Windows-to-Linux.
- Imported key authenticates existing V3 snapshots; an unrelated key does not.
- Rotation across mixed V2/V3 stores preserves all data and never modifies the original store on failure.
- Injected process termination at each swap boundary recovers either the complete old store or complete new store.
- Concurrent watcher/snapshot operations cannot race key rotation.
- Memory buffers containing key material are cleared on all success and error paths.

Until these tests pass, do not enable cross-device restore, key export, or key rotation in the UI. Do not treat copying a DPAPI blob or a Linux key file as migration.


## Implementation progress — non-destructive re-encryption primitive

The core now exposes BackupManager::rekey_snapshot_store. It creates a separate destination store, preserves snapshot IDs, upgrades V2 snapshots to V3 encrypted snapshots, re-encrypts V3 snapshots, verifies plaintext size/SHA-256 before and after encryption, and reopens every staged snapshot with the new key. The source store is not modified. This primitive is not yet a coordinated key rotation: transaction journaling, atomic store/key swap, rollback, and crash recovery remain required before rotation can be enabled.


## Exclusive rotation operation lock

`BackupRotationLock` now provides a process-wide, non-blocking exclusive lock. Windows uses `LockFileEx` and opens the lock without delete sharing so its path cannot be replaced while held; POSIX uses `flock` on a private, no-follow regular file. The lock file remains on disk by design: ownership is represented by the kernel lock, so a process crash releases the lock without stale-lock cleanup. The coordinator must hold this lock across preparation, journal transitions, both store/key swaps, verification, and recovery.

This is a locking primitive and its contention test only. The transactional coordinator, safe swap/recovery algorithm, and crash/fault-injection tests remain outstanding.

## Transaction journal storage

BackupRotationJournalStore is implemented as a durable, versioned, HMAC-authenticated journal primitive. It stores transaction phase, active/staged/rollback paths for the snapshot store and protected key, plus old/new key fingerprints. It rejects unsafe path layouts and tampering. The coordinator and idempotent crash-recovery state machine are still outstanding; the primitive alone does not make rotation safe.


## In-process operation coordination

BackupOperationGate provides a recursive in-process mutex for backup manager operations and watcher scans. Every BackupManager operation acquires the gate, including create, verify, restore, list, prune, and rekey. BackupChangeWatcher::poll and reset acquire it as well. Pass manager.operation_gate() to the watcher constructor so both components participate in the same critical section. Recursive acquisition is intentional because restore, prune, and rekey call other manager operations internally.

The gate serializes threads in one process only. Cross-process exclusion remains the responsibility of BackupRotationLock; a future rotation coordinator must acquire both locks before staging or swapping stores and keys. Existing callers that construct a watcher without the shared gate receive a private gate and therefore do not coordinate with a separate manager instance.

## Recovery prerequisite — non-creating key reads

`BackupKeyStore::load_existing` and its platform implementation read a protected key only when the file already exists. Unlike `load_or_create`, this operation never creates a random replacement key. This distinction is mandatory during crash recovery: a missing rollback key must be reported as missing, not silently replaced with a new key. Linux validates ownership, regular-file type, link count, and private permissions; Windows decrypts the existing DPAPI-protected blob. Cross-platform tests cover both successful reads and the missing-file no-create guarantee.

This is a recovery prerequisite, not the transaction coordinator. Store/key swaps, idempotent recovery decisions, and injected crash-boundary tests remain required.


## Transactional rotation coordinator

BackupRotationCoordinator coordinates the snapshot store and protected key as one journaled operation. It acquires the inter-process rotation lock and the manager's shared in-process operation gate, prepares and verifies a re-encrypted staging store, stages the replacement key, then performs the store and key renames with a durable journal phase update after each boundary. An unfinished transaction is rolled back using the retained old key; a committed transaction completes cleanup. Recovery uses only non-creating key reads and fails closed when the journal cannot be authenticated.

The rollback key is kept at a deterministic sibling path so recovery can locate the old journal-authentication key before parsing the authenticated journal. The key rollback artifact is removed only after the journal is removed. The manager supplied to the coordinator must point at the same active snapshot directory passed to the coordinator, and any change watcher must share the manager's operation gate.


The next validation increment is deterministic fault injection around each rename, journal publication, and cleanup boundary. Until those cases are covered by automated tests on both Windows and Linux, the coordinator remains a staged capability rather than an enabled background operation.
