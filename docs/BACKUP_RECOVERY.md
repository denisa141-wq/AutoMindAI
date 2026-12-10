# Backup and recovery core

Status: authenticated snapshot foundation. The manager uses a real platform SHA-256 implementation and authenticates each manifest with HMAC-SHA-256.

## Implemented

- Explicit caller-selected relative files only; absolute paths, traversal, duplicate entries and symbolic links are rejected.
- Backup destination must be outside the source root.
- Snapshots are assembled in a staging directory and published only after copied files pass size and SHA-256 verification.
- Version 2 manifests record relative path, byte size and SHA-256 digest, then append an HMAC-SHA-256 over the complete canonical manifest body.
- Manifest authentication is checked before records are parsed or used for restore.
- HMAC comparison is constant-time.
- Windows uses the operating-system CNG/BCrypt cryptographic provider. Linux uses OpenSSL EVP and HMAC.
- Restore verifies the authenticated snapshot and stages every file before replacement. Existing files are moved to a rollback tree.
- If replacement fails, already replaced files are rolled back. If rollback itself fails, recovery files are deliberately preserved and their path is returned.
- Snapshot creation does not delete source files or modify ECU/firmware/calibration data.
- Tests verify the standard SHA-256 and HMAC-SHA-256 known-answer vectors, manifest tampering, malformed records, file corruption and restore behavior.

## Key management contract

The caller must supply a random secret key of at least 32 bytes to the manager. The key is held by the caller and passed as a non-owning byte span; its storage must outlive the manager. Do not write the key into the snapshot, manifest, source tree, logs or repository. Production integration must load/create it through a protected OS facility (Windows DPAPI/CNG-backed storage; an equivalent protected secret store on other platforms), restrict access to the application identity, and provide a deliberate key-rotation/recovery procedure. Losing the key makes authenticated snapshots unverifiable.

The core deliberately does not generate or persist a key because secure provisioning depends on the application's identity and platform deployment model.

## Not yet implemented

- Protected OS key provisioning and rotation UI.
- Encryption at rest (HMAC authenticates; it does not encrypt).
- Automatic file-change watcher and debounce.
- Retention policies, incremental/deduplicated snapshots and scheduling.
- UI controls, status notifications and cloud replication.
- Windows crash/power-loss and real-storage validation.

This is a hardened core, not yet a complete unattended backup product.

## API

Construct the manager with a trusted source root, a backup root outside that source root, a production crypto provider (normally PlatformCryptoProvider) and a caller-owned random key of at least 32 bytes. Call create_snapshot with an explicit allowlist of relative files. restore_snapshot verifies the HMAC and file digests before replacing any file.
