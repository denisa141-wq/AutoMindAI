# DevAgent Stage 2–4 — consolidated integration report

Date: 2027-01-01
Branch: integration/devagent-combined-20270101
Base: AutoMindAI main 850a664a9d773caaeef1b3ddb297d9ef27299e37

## Scope and preservation

This branch consolidates DevAgent local-model proposal generation (Stage 2), isolated candidate snapshots (Stage 3), and the opt-in chroot+seccomp build/test fallback (Stage 4). It is based directly on the current GitHub main and contains no Android, Qt, UE5, Rust-agent, backtest, MHR, anatomy, or unrelated peer-agent working-tree changes.

The working copies of other agents were inventoried and left untouched. In particular, dirty Android changes in /home/admin/workspace/AutoMindAI, the Android phone-build worktree, the Rust-agent worktree, and backtest-metrics worktree were not copied into this branch. Existing PRs #517, #519, and the documentation handoff PR #521 were not modified.

Before integration, a complete Git bundle and archives of the Stage 2, Stage 3, and Stage 4 working trees were created under:
 /mnt/workspace/AutoMindAI-sandbox/recovery-backups/20270101T0845Z

The bundle was verified with git bundle verify; the Stage 4 archive passed tar listing validation. SHA-256 digests are recorded in the backup directory's SHA256SUMS file.

## Stage 2 — local-model proposal pipeline

The optional Linux-only local model pipeline adds:
- CodeProposalEngine with an explicit task manifest, bounded file count/context/patch sizes, and manifest-only file access.
- Protected-path and secret-marker rejection, symlink/binary/generated-file rejection, and no model access to protected automotive safety, ECU/OBD/ADAS, security, anatomy/avatar rig, or third-party boundaries.
- Untrusted model output parsing and full-file replacement validation.
- UnifiedDiffGenerator using /usr/bin/diff through posix_spawn without a shell.
- GitPatchVerifier using /usr/bin/git apply --check, bounded execution, sanitized environment, and no patch application to the source checkout.
- Review-only proposal artifacts with patch_applied=false and commands_executed=false.
- LocalModelHttpTransport restricted to literal loopback HTTP URLs, bounded request/response sizes, bounded timeouts, disabled redirects and proxy use, and cancellation support.
- CMake option AUTOMINDAI_DEVAGENT_ENABLE_LOCAL_LLM, default OFF.

The model binary and API key remain external to the repository. No model weights, model API key, or credentials were added to Git.

## Stage 3 — candidate snapshot pipeline

The candidate snapshot engine adds:
- Clean Git HEAD and source-state checks before creating a candidate.
- A clean archive of the repository HEAD, not a copy of uncommitted source state.
- Bounded allowlisted source/test paths and symlink/special-file rejection.
- Patch application only inside a private non-Git candidate snapshot.
- Separate candidate verification/build/test flow.
- No writes to the original source workspace and no automatic promotion to verified storage.

## Stage 4 — chroot+seccomp build/test fallback

Stage 4 adds an opt-in Linux ChrootSeccomp backend for hosts where Landlock is unavailable, but only when explicitly configured with a validated root-owned immutable GCC 11 x86_64 toolchain and a non-root sandbox UID/GID.

The backend:
- Verifies toolchain root ownership/modes, required files, GCC layout, manifest, and rejects symlinks and special files.
- Creates a per-run chroot under a root-owned scratch directory.
- Copies the project into the isolated run workspace and assigns it to the sandbox identity.
- Enters chroot, clears supplementary groups, drops GID/UID, sets no_new_privs and applies resource limits.
- Applies seccomp restrictions for network, namespace, mount, privilege changes, kernel-control interfaces, and other sensitive syscalls; build and test phases have separate process-creation policy.
- Retains successful output only in review storage; the source workspace remains unchanged.

The toolchain preparer was corrected to emit real newline characters in passwd/group files, smoke-test source and manifest, and resolve the host chroot utility through its absolute system path when /usr/sbin is not in PATH. The seccomp filter also explicitly rejects the x32 syscall ABI on x86_64 before matching native syscall numbers.

This fallback is not equivalent to a VM or full user/mount/PID/network namespace container. It must remain opt-in and fail closed. It must not be enabled for production workloads until the positive chroot isolation tests pass on the target host.

## Validation performed on 2027-01-01

- Standalone DevAgent Release configure/build with AUTOMINDAI_DEVAGENT_ENABLE_LOCAL_LLM=ON: PASS.
- Strict C++ warnings (-Wall -Wextra -Wpedantic -Werror): enabled and build passed.
- Full standalone CTest: 31 tests registered; 29 PASS, 2 SKIP, 0 FAIL.
- Passing test targets include runtime, scheduler, compiler discovery, Bubblewrap executor, APSDS, local model HTTP transport, code proposal engine, candidate snapshot engine and systemd notifier.
- The two skipped targets are restricted_process_executor_tests and build_test_engine_tests. This host kernel is Linux 5.10.134-18.0.16.lifsea8.x86_64 and does not expose Landlock (landlock_create_ruleset returns ENOSYS). The positive chroot E2E test requires the GCC chroot toolchain under preparation.
- Root integrated AutoMindAI CMake configure/build with AUTOMINDAI_BUILD_DEVAGENT=ON, local model support ON, and target automindai-devagent: PASS. CLI version check returned AutoMindAI DevAgent 0.1.0.
- Qt GUI target was disabled because Qt 6.2+ with Qt Network SDK was unavailable on this host. This is an environment limitation, not a Qt build pass.
- Python syntax compilation of prepare-chroot-toolchain.py and shell syntax checks of the local model scripts: PASS.
- git diff --check: PASS before documentation updates; it will be rerun before commit.

## Remaining release gates

1. Complete preparation and structural validation of the GCC 11 chroot toolchain.
2. Run the positive build_test_engine_tests chroot+seccomp E2E with the configured toolchain; verify process identity, denied syscalls, unavailable host secrets/procfs, read-only toolchain, writable project sandbox, artifact retention in review, and unchanged source.
3. Re-run the full DevAgent CTest suite with the chroot toolchain environment configured.
4. Re-run FILE_MANIFEST validation and final strict build after all documentation and manifest updates.
5. Push this consolidated branch and open a draft PR. Keep main unchanged until review and all required gates pass.

## Release status

Stages 2 and 3 build and pass their unit-test targets. The Stage 4 implementation compiles and its tests compile, but its positive chroot E2E is pending the toolchain preparation. This branch is a review candidate, not a production release.
