# Architecture and implementation status

## Purpose

AutoMindAI DevAgent is a C++20 core library for safe task scheduling, resource-aware dispatch, runtime execution through host-supplied native handlers, audit logging, and policy-gated planning. It is a subsystem foundation, not yet a complete autonomous 24/7 daemon.

## Current executable status

The `automindai-devagent` executable exposes `run/snapshot/status/enqueue/task/cancel/restart/stop` commands over the local RuntimeControlServer. The `run` command always registers the safe `diagnostics.ping` handler and registers `rust_evolution.audit` only when an explicit `--workspace PATH` is supplied. The audit handler validates a canonical bounded payload and current workspace fingerprint, performs a read-only bounded inventory, extracts heuristic C/C++ include, Python import, Rust use, Cargo dependency and CMake build edges, observes cooperative pause/cancellation, and writes an idempotent report beneath the runtime data directory. It does not execute repository content or mutate the source workspace. No migration handler is registered. A Linux systemd unit is supplied for process-level restart and resource limits; the unit is not automatically enabled or deployed.

The library components below are implemented and covered by CMake test targets. Their presence in the library must not be confused with end-to-end deployment readiness.

## Implemented core

- **Scheduler:** priority/FIFO dispatch, SQLite persistence, WAL and FULL synchronous mode, pause/resume, cooperative cancellation, interrupted-task recovery, legacy snapshot migration, and bounded retry support.
- **Resource monitoring:** validates CPU, memory, disk and optional GPU telemetry; applies throttling and hysteresis; admits interactive work while restricting background concurrency.
- **System sampling:** reads CPU and memory on Windows and Linux and monitors free space at a configured path. GPU sampling is not implemented. The first CPU sample establishes a baseline.
- **Resource-aware scheduler:** applies telemetry-derived admission limits before dispatch, separates concurrency admission caps from active-work pause signals, and fails closed on missing/throwing telemetry.
- **RuntimeService:** runs tasks through host-supplied native `TaskExecutor` or `CooperativeTaskExecutor` handlers, supports cancellation and pause checkpoints, bounded retry backoff, stop tokens, optional audit events, and a live interactive-workload probe. Cooperative checkpoints refresh resource/interaction state while a long-running handler is active. It does not interpret task payloads as shell commands or scripts.
- **RuntimeWorkerPool:** runs a bounded number of RuntimeService workers and reserves configurable worker slots for High/Critical tasks. Reserved workers dispatch interactive priorities only; general workers handle all priorities. Stop and join are cooperative, worker statistics are aggregated, and unexpected thread exceptions are contained and exposed through health/failure metrics. It does not restart failed workers or recover in-flight tasks; RuntimeSupervisor performs this recovery by stopping and destroying the old graph, constructing a fresh Scheduler for the same database, calling `load()` to recover abandoned Running tasks, then rebuilding the dispatcher and pool. In-place `load()` is rejected while this Scheduler instance still has Running or CancelRequested handlers.
- **RuntimeSupervisor:** owns the in-process watchdog lifecycle through a factory-created runtime graph. It validates fresh Scheduler/dispatcher/worker-pool instances, loads durable scheduler state before starting workers, monitors health, and performs bounded exponential-backoff reconstruction after worker failure or an explicit restart request. The host must run `run()` on a dedicated thread and join it before destruction. Process-level restarts remain the responsibility of systemd, Windows Service, or another external service manager.
- **RuntimeHost:** owns SystemResourceSampler, ResourceMonitor and AuditLog, creates a fresh Scheduler/ResourceAwareScheduler/RuntimeWorkerPool graph, and supplies the shared audit sink to RuntimeService. It is an embeddable host bootstrap, not an installed daemon; the owner must join the thread executing `run()` before destruction.
- **TaskHandlerRegistry:** resolves each ScheduledTask to a canonical handler type and dispatches only to explicitly registered cooperative handlers under a shared mutex. Unknown or invalid types fail closed; handler callbacks run outside the registry lock and must be thread-safe.
- **Build/Test Engine runtime handler:** Linux run mode registers build_test.run only when a configured sandbox backend and compiler are validated. Landlock is preferred. When it is unavailable, an explicitly configured root-owned immutable GCC 11 x86_64 chroot toolchain can enable the ChrootSeccomp fallback; the runtime creates a per-run chroot, drops to an unused non-root identity, applies seccomp restrictions, and fails closed if any prerequisite fails. The versioned payload identifies a project staged under the adaptive workspace and explicit relative C++ source paths. It snapshots the project, compiles and runs the test binary inside the selected boundary, forwards cooperative pause/cancellation, and retains the verdict under sandbox/review or sandbox/rejected. A successful build/test only requests review; it never promotes code to verified storage. The chroot fallback is not a VM or full namespace container and must pass positive isolation tests before deployment.
- **RuntimeControlServer/Client:** exposes a same-user AF_UNIX control channel for status, enqueue, restart and stop. It uses bounded length-prefixed messages, validates socket ownership/mode and checks peer credentials; it does not open a network listener.

RuntimeControl Enqueue is idempotent for a stable task ID when the persisted payload and priority are identical. A retry after a lost IPC response therefore succeeds without adding or executing a second task, even if the original task has already reached a terminal state. Reusing the same ID with different payload or priority is rejected as a conflict. This guarantee is scoped to the RuntimeSupervisor acceptance boundary; Scheduler::enqueue remains strict about duplicate IDs, and handlers still must be idempotent because a process crash can occur after an external side effect but before durable completion.
- **Audit log:** writes structured events to SQLite and uses triggers to reject ordinary UPDATE and DELETE operations. This is append-only at the schema level, not cryptographic tamper-proof storage.
- **APSDS:** validates evidence-backed proposals, allowlisted domains, risk approvals, step order and resource limits; persists planning state and reconciles it with its scheduler during recovery.
- **Rust evolution QA:** the artifact verifier validates persisted report bytes, canonical snapshot metadata, required sections, bounded counters and safety boundary. A separate source-QA implementation independently re-enumerates the workspace and recomputes the bounded snapshot fingerprint before runtime/offline audit success. It detects changed or omitted inventory inputs and rejects symlinks, path escapes, oversized inputs, cancellation and pause failures. The fingerprint remains FNV-1a for freshness only, not a cryptographic signature; source QA is not exact-diff owner approval and does not authorize source mutation.

## Persistence and delivery semantics

The scheduler stores task state and retry deadlines in SQLite. Existing databases are migrated by adding the retry-deadline column with a zero default. Delayed retries do not block dispatch of ready interactive work.

Recovery is **at-least-once**, not exactly-once. A task found in Running state after restart is returned to Pending. A handler may therefore be invoked again after a crash, including when an external side effect completed but the completion record was not committed. Production handlers must be idempotent and use stable idempotency keys for external operations.

APSDS currently uses an append-only text journal with strict field/control-character validation, a 64 MiB total-size limit and a 10,000-goal recovery cap. Each appended record is written through a low-level append handle and flushed to stable storage (`fsync` on POSIX, `FlushFileBuffers` on Windows) before the in-memory state is committed. A failed write or flush disables further APSDS mutations until restore. This does not make the journal and scheduler database one transaction; crash recovery remains fail-closed and journal compaction plus transactional integration remain future work.

## Runtime integration boundary

The host application may supply application-specific native handlers through TaskHandlerRegistry. The CLI exposes local runtime status/enqueue/task-status/quarantine/restart/stop commands. The typed build_test.run handler requires a validated sandbox backend and configured compiler. Landlock is preferred; if unavailable, an explicitly configured immutable GCC 11 x86_64 chroot+seccomp fallback may be selected. If neither backend is available, the handler remains disabled. Opt-in code proposals, clean-HEAD candidate snapshots, and candidate-only patch application are separate controlled stages; they do not directly mutate the source workspace or default branch.

No production LLM Gateway, RAG/project-memory adapter, or full production GitHub automation adapter is integrated in this repository. The opt-in local model transport is loopback-only; generated patches are verified without applying them to the source tree. Candidate snapshot operations remain isolated from the source checkout. Build/Test Engine accepts a controlled manifest and sends successful artifacts to review, never directly to verified storage.

## Resource policy

Interactive work takes priority. RuntimeWorkerPool reserves at least one worker by default for High/Critical tasks. Invalid or unavailable telemetry blocks background dispatch while allowing interactive tasks through and remains latched until recovery thresholds are met. Throttled conditions reduce new background admissions; critical conditions pause cooperative background handlers. Operator pause is independent of resource pause. CPU/memory thresholds and concurrency limits are configurable. The sampler currently does not report GPU utilization.

## Security and protected operations

- Task payloads are data, never shell commands or scripts.
- Runtime handlers are supplied by the host; cancellation is cooperative.
- APSDS approvals and allowlisted mission domains do not grant shell, arbitrary network, unrestricted filesystem, credential, ECU-write, firmware, or connected-vehicle capabilities.
- Changes to AutoMindAI skeletons, bone hierarchy, anatomy, muscles, tendons, skin weights, facial rig, or deformation require compatibility analysis, backup and dedicated validation.
- Secrets must not be committed or included in audit logs.
- The audit database and APSDS journal require filesystem access controls and backup protection.

## Planned work before 24/7 deployment

1. Add application-specific, reviewed task handlers and a read-only GitHub adapter; unknown handler types must continue to fail closed.
2. Add Windows Service integration and platform-specific local IPC tests.
3. Add process-level heartbeat/health monitoring and verify systemd restart/recovery behavior under crash and resource-pressure tests.
4. Add durable backups, restore drills, APSDS journal durability/compaction and task idempotency contracts.
5. Expand Windows and Linux platform-specific integration tests, including local IPC, service lifecycle, and fault-injection coverage.
6. Integrate GitHub read-only inspection first, then isolated validation and controlled write operations.
7. Integrate LLM, memory and RAG services only through separately permissioned adapters.
8. Add load, fault-injection, network-loss and resource-pressure tests.

DevAgent must remain in development status until these deployment and recovery requirements have been verified.

## Build and test

```sh
cmake -S . -B build -DAUTOMINDAI_BUILD_TESTS=ON
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
```

## Local model proposal boundary

The optional `code.propose_patch` handler reuses the repository's
OpenAI-compatible model provider with a loopback-only libcurl transport. A
manifest allowlists a small set of source files; model output is parsed as
complete file replacements, converted to a unified diff, and checked with
`git apply --check`. The artifact is retained for review only. The separate `code.apply_candidate`
handler verifies accepted proposal metadata, exports a clean Git HEAD with
`git archive`, and applies the patch only in a private non-Git candidate snapshot.
The source workspace remains unchanged; candidate creation does not execute
commands or promote changes. A separate `code.verify_candidate` handler can pass
a candidate and explicit C++ `test_source` files to BuildTestEngine when Landlock
is available. See `../../docs/DEVAGENT_CODE_PROPOSAL_PIPELINE_RU.md`
and `../../docs/DEVAGENT_CANDIDATE_SNAPSHOT_RU.md` for the operational limits.
