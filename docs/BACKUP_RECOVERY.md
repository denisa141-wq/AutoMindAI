# Backup and recovery core

Status: initial C++20 backup engine foundation. This module is not yet wired to automatic file-change monitoring or the desktop UI.

## Implemented

- Explicit caller-selected relative files only; absolute paths, traversal, duplicate entries and symbolic links are rejected.
- Backup destination must be outside the source root.
- Snapshots are assembled in a staging directory and published only after copied files pass size and digest verification.
- A bounded, versioned manifest records relative path, byte size and SHA-256 digest.
- Verification checks manifest structure, path safety, file type, size and digest before restore.
- Restore stages and verifies every file before replacement. Existing files are moved to a rollback tree.
- If replacement fails, already replaced files are rolled back. If rollback itself fails, recovery files are deliberately preserved and their path is returned.
- Snapshot creation does not delete source files or modify ECU/firmware/calibration data.

## Required production integration

`Sha256Provider` is injected. Tests use a deterministic fake digest, **not** a cryptographic implementation. Production must inject a vetted SHA-256 provider, such as Windows CNG/BCrypt and a maintained cryptographic library on other platforms. Never use the test digest in production.

The manifest currently detects accidental corruption, not an attacker able to rewrite both data and manifest. Production hardening must authenticate manifests (HMAC or digital signature with protected keys), encrypt sensitive backup contents, apply access controls and audit restore operations.

## Not yet implemented

- Automatic file-change watcher and debounce.
- Retention policies, incremental/deduplicated snapshots and scheduling.
- UI controls, status notifications and cloud replication.
- Production cryptographic provider and encryption at rest.
- Windows crash/power-loss and real-storage validation.

This is a tested core foundation, not a complete unattended backup product.

## API

Construct `BackupManager` with a trusted source root, a backup root outside that source root, and a production `Sha256Provider`. Call `create_snapshot` with an explicit allowlist of relative files. `restore_snapshot` verifies the snapshot before replacing any file.
