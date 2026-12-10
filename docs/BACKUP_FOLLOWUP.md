# Backup subsystem follow-up

## Current change

- A deleted path in the configured allowlist no longer prevents a snapshot of other valid files.
- Missing paths remain in the allowlist so the watcher can detect their recreation.
- Symlinks and non-regular files still stop the backup operation; they are not silently skipped.
- If every selected file is missing, no empty snapshot is created and existing snapshots are retained.
- Retention pruning runs only after a new snapshot has been created successfully.
- A Qt controller regression test covers a mixed change/deletion, and verifies that both the previous and new snapshots remain valid.

## Eight-step completion gate

1. Allowlist deletion handling — implemented in this change.
2. Qt controller regression test — added to CTest when the Qt GUI dependencies are available.
3. Previous-snapshot preservation — covered by the regression test.
4. Production crypto audit — AES-GCM is provided by Windows CNG or OpenSSL; the XOR implementation in `TestDigest` is test-only and must never be used by production code.
5. Windows temporary-file ACL review — still required.
6. Crash/power-loss recovery journal and interrupted-restore recovery — still required.
7. Secure key export/rotation for migration to another computer — still required; DPAPI CurrentUser keys are intentionally not portable.
8. Full Windows/Linux security audit and CI on the final PR commit — required before merge.

## Operational limitation

Automatic change monitoring runs only while the desktop application is running. This change does not add a background Windows service or scheduled task.
