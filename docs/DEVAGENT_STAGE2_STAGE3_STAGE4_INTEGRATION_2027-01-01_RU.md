# DevAgent Stage 2–4 — consolidated integration report

Date: 2027-01-01
Branch: integration/devagent-combined-20270101
Base: AutoMindAI main 850a664a9d773caaeef1b3ddb297d9ef27299e37

## Scope and preservation

This branch consolidates DevAgent local-model proposal generation (Stage 2), isolated candidate snapshots (Stage 3), and the opt-in chroot+seccomp build/test fallback (Stage 4). It is based directly on the current GitHub main and contains no Android, Qt, UE5, Rust-agent, backtest, MHR, anatomy, or unrelated peer-agent working-tree changes.

The working copies of other agents were inventoried and left untouched. In particular, dirty Android changes in /home/admin/workspace/AutoMindAI, the Android phone-build worktree, the Rust-agent worktree, and backtest-metrics worktree were not copied into this branch. Existing independent PRs #517 and #521 were not modified. The superseded Stage 3-only PR #525 was closed in favor of the consolidated Stage 2–4 PR #529; its branch was preserved.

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
- Candidate source reads and fingerprint scans use O_NOFOLLOW file descriptors and before/after inode/size/time validation to reject symlink replacement and concurrent mutation.

## Stage 4 — chroot+seccomp build/test fallback

Stage 4 adds an opt-in Linux ChrootSeccomp backend for hosts where Landlock is unavailable, but only when explicitly configured with a validated root-owned immutable GCC 11 x86_64 toolchain and a non-root sandbox UID/GID.

The backend:
- Verifies toolchain root ownership/modes, required files, GCC layout, manifest, and rejects symlinks and special files.
- Rejects toolchain roots beneath writable or untrusted parent directories.
- Creates a per-run chroot under a root-owned scratch directory.
- Copies the project into the isolated run workspace and assigns it to the sandbox identity.
- Enters chroot, clears supplementary groups, drops GID/UID, sets no_new_privs and applies resource limits.
- Applies seccomp restrictions for network, namespace, mount, privilege changes, kernel-control interfaces, and other sensitive syscalls; build and test phases have separate process-creation policy.
- Retains successful output only in review storage; the source workspace remains unchanged.

The toolchain preparer emits valid passwd/group files, smoke-tests source and manifest, and resolves host chroot through its absolute path. The seccomp filter explicitly rejects the x32 syscall ABI on x86_64 before matching native syscall numbers.

This fallback is not equivalent to a VM or full user/mount/PID/network namespace container. It must remain opt-in and fail closed.

### Ограничение запуска через systemd — отдельный release gate

Проверка deployment unit выявила важное различие между root-run E2E и штатной службой:
- `deploy/systemd/automindai-devagent.service` запускает процесс как `User=automindai`, `Group=automindai` и включает `NoNewPrivileges=true`.
- Текущий `BuildTestEngine` и `prepare_chroot_workspace` явно требуют `geteuid() == 0`; `RestrictedProcessExecutor` также отклоняет chroot-режим при непривилегированном effective UID.
- Поэтому положительный E2E, выполненный от root, подтверждает chroot backend только в привилегированном контексте. В штатной systemd-службе без отдельного привилегированного компонента ChrootSeccomp будет `SandboxUnavailable`; при доступном Landlock используется Landlock backend.

**Не устранять это выдачей `CAP_SETUID` / `CAP_SETGID` долгоживущему DevAgent.** Такие capabilities позволили бы скомпрометированному процессу менять собственные UID/GID и существенно расширили бы последствия компрометации. Для production fallback нужен отдельный минимальный root-owned helper/service с узким аутентифицированным IPC, фиксированным протоколом заданий, строгой проверкой workspace/toolchain/UID/GID, лимитами и закрытием лишних файловых дескрипторов. Такой helper пока не реализован и не проверен.

До его появления Stage 4 считается проверенным как root-run isolated E2E, но **не готовым к автоматическому включению в непривилегированном systemd runtime**. Это известное release-ограничение; не менять systemd User=automindai и не ослаблять privilege boundary ради включения fallback.

## Validation performed on 2027-01-01

- Standalone DevAgent Release configure/build with AUTOMINDAI_DEVAGENT_ENABLE_LOCAL_LLM=ON: PASS.
- Strict C++ warnings (-Wall -Wextra -Wpedantic -Werror): enabled and build passed.
- Root integrated AutoMindAI CMake configure/build with AUTOMINDAI_BUILD_DEVAGENT=ON, local model support ON, and target automindai-devagent: PASS. CLI version check returned AutoMindAI DevAgent 0.1.0.
- Chroot toolchain GCC 11 build/test positive path: PASS. The isolated Build/Test Engine test ran with AUTOMINDAI_DEVAGENT_CHROOT_TOOLCHAIN_ROOT=/mnt/systemDisk/automindai-toolchains/gcc11-chroot; automindai_build_test_engine_tests passed 1/1.
- Full standalone CTest with the configured ChrootSeccomp toolchain: 31 tests registered; 30 PASS, 1 SKIP, 0 FAIL. The sole skip is automindai_restricted_process_executor_tests, which specifically requires Landlock. The Build/Test Engine positive chroot E2E test passed.
- Passing test targets include runtime, scheduler, compiler discovery, restricted-executor fail-closed behavior, Build/Test Engine, Bubblewrap executor, APSDS, local model HTTP transport, code proposal engine, candidate snapshot engine and systemd notifier.
- Qt GUI target was disabled because Qt 6.2+ with Qt Network SDK was unavailable on this host. This is an environment limitation, not a Qt build pass.
- Python syntax compilation of prepare-chroot-toolchain.py and shell syntax checks of the local model scripts: PASS.
- FILE_MANIFEST validation and git diff --check: PASS before this final documentation update; rerun after manifest refresh.

## Remaining release gates

1. Re-run FILE_MANIFEST validation and final strict build after this documentation and manifest update.
2. Complete current-head GitHub Actions for the consolidated PR, including Linux and Windows C++ CI plus AutoMindAI integration checks.
3. Review the security boundary and retain the explicit opt-in/fail-closed behavior. Do not equate chroot+seccomp with VM or full namespace isolation.

## Release status

Stages 2 and 3 build and their unit-test targets pass. Stage 4's positive chroot+seccomp Build/Test Engine E2E now passes with the prepared GCC 11 toolchain. One Landlock-only executor test is skipped on this kernel because Landlock is not exposed. The branch is ready for code review, but it is not yet a production release; current-head GitHub CI remains a required gate.
