# APSDS local audit — 2026-12-26

## Scope
Read-only review of the latest same-runtime APSDS recovery change in:
- `src/apsds.cpp`
- `src/scheduler.cpp`
- `tests/apsds_tests.cpp`
- `CMakeLists.txt`

No source or test files were changed in this audit.

## Findings
1. The recovery marker `scheduler_reconciliation_pending_` is set when the planning journal has durably recorded completion but scheduler finalization fails.
2. While that marker is set, `ApsdsRuntime::restore()` skips `Scheduler::load()`, preserving the in-memory Running row and avoiding replay of an already active handler.
3. `Scheduler::reconcile_completed()` restores the previous in-memory task state when durable save fails. This supports a later retry after the storage failure is removed.
4. The test `verify_scheduler_completion_failure_recovers_in_same_runtime()` now covers: failed completion persistence, dispatch lockout, failed reconciliation, retained lockout, successful retry, and durable Completed state.
5. The APSDS CTest target is registered in the current CMakeLists.txt.

## Verification status
- Static source/test review: performed.
- CMake configuration: existing cache only; not refreshed.
- Current test executable: stale. Its modification time is 2026-12-26 18:03:44, while `src/apsds.cpp` is 20:29:10 and `tests/apsds_tests.cpp` is 20:31:13.
- Current DevAgent executable: stale. Its modification time is 18:05:27.
- Rebuild and CTest: not run in this pass.
- Git working-tree status: not verified.
- GitHub: unavailable due exhausted credentials.

## Required next actions
1. Run `git status --short` in both repositories before editing or backing up further.
2. Reconfigure/rebuild DevAgent from current sources with warnings-as-errors.
3. Run `ctest --test-dir build --output-on-failure`, then repeat the APSDS test after the targeted test executable is rebuilt.
4. If tests fail, fix the root cause and repeat the full suite.
5. Do not publish or merge until local verification succeeds and GitHub access is restored.

## Constraints
The current connected file/search interface does not provide a permitted terminal execution path for this pass. The previously rejected terminal-start action was not retried. No build/test success is claimed.
