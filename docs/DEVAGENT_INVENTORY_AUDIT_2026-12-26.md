# AutoMindAI DevAgent — inventory and audit
Date: 2026-12-26
Workspace: /home/ubuntu/AutoMindAI-DevAgent
Scope: source inventory, architecture/capability review, local build and CTest, runtime/service inspection, read-only workspace audit.
GitHub: not contacted; no push, PR, merge, or remote mutation.

## 1. Intended product (from the supplied Knowledge Base)
DevAgent is intended to be a 24/7 engineering agent: ingest tasks/alerts, prioritize, check resources, plan, execute in an isolated sandbox, independently verify, then prepare a PR or escalate. It should detect recurring defects and technical debt, propose bounded changes, measure before/after, and require human approval at the appropriate risk level. L0 covers safe local checks/drafts; L1 ordinary code with review and green CI; L2 architecture/dependency/infrastructure changes with domain-owner review; L3 protected anatomy/rigging and automotive-safety work requires dual expert approval. It must not write directly to main or deploy to production by default.

## 2. Current source inventory
- C++20 project with CMake/CTest.
- 63 files under src/, include/, tests/; approximately 14,964 C++ lines.
- Read-only workspace audit counted 76 workspace files, 66 source/build files read, 20 test-path files, 1 CMake manifest, and 1 oversized vendored file inventoried by path/size only.
- 24 CTest targets are registered.
- Main modules: Scheduler, ResourceMonitor/Policy, SystemResourceSampler, ResourceAwareScheduler, RuntimeService, RuntimeWorkerPool, RuntimeSupervisor, RuntimeHost, RuntimeControlServer/Client, TaskHandlerRegistry, AuditLog, APSDS, restricted process executor, Bubblewrap executor, Rust-evolution inventory and QA.

## 3. What works now (confirmed in this audit)
- SQLite-backed priority queue, FIFO within priority, persistence/recovery, pause/resume, cooperative cancellation and bounded retry.
- Resource-aware dispatch and interactive-workload priority; invalid telemetry fails closed for background work.
- Bounded worker pool, runtime health reporting and in-process supervisor/reconstruction.
- Local same-user IPC; typed allowlisted handlers; task payloads are not interpreted as shell commands.
- Structured SQLite audit log and policy-gated APSDS goals/steps.
- Built-in task handlers are limited to diagnostics.ping and read-only workspace audit; the engineering/workspace-audit step has an independent verifier.
- CLI supports runtime control, task operations, goal inspection/submission/authorization, and offline read-only audit.
- Offline audit executed against this repository and independently verified its report. Snapshot: 57c0f7cdde9a1be2. Report is outside the source tree under /home/ubuntu/automindai-audits/devagent-current/.

## 4. Verification results
- CMake incremental build: PASS; 38 build steps completed. Build log contained no warning or error diagnostics; the core target uses -Wall -Wextra -Wpedantic -Werror.
- CTest: PASS, 24/24, 0 failures; total 40.97 seconds.
- Local integration runtime: Running/healthy; 2 active workers; 0 worker failures; 0 restart attempts; last_error empty.
- One integration smoke goal is recorded as completed.
- Read-only offline audit and artifact verification: PASS.
- No source files were changed by the offline audit.

## 5. Findings / blockers
1. The repository working tree already contains 15 modified tracked files and one untracked audit document; branch main is ahead of origin/main by 3 commits. These changes were preserved. No GitHub operation was attempted.
2. The freshly built workspace binary differs from /usr/local/bin/automindai-devagent (different SHA-256 and modification time). The installed systemd service is running the older installed binary, not the just-verified workspace build.
3. The installed /etc/systemd/system/automindai-devagent.service differs from deploy/systemd/automindai-devagent.service in the repository. The installed unit runs under the dedicated automindai user with a 0700 state directory; the ubuntu user cannot access its control socket. systemctl reports the service active/enabled, but CLI status from the ubuntu account cannot inspect that service state.
4. The system journal contains an earlier startup failure (std::bad_array_new_length) and repeated restarts around 16:14 UTC. The service subsequently started successfully at 16:28 UTC and was still active during this audit. The historical failure was not reproduced by the current unit tests; its original cause is not yet established.
5. Bubblewrap is not installed and unprivileged user namespaces are unavailable on this host. The Bubblewrap executor therefore cannot provide an OS-isolated execution environment here and must fail closed. Passing its unit tests does not establish that the sandbox can run on this host.
6. No LLM Gateway, RAG/project memory adapter, GitHub adapter, source-patching workflow, isolated build/test task handler, or production task-handler catalogue is integrated. The current agent cannot independently understand an issue with an LLM, modify source code, run a code-change pipeline, create a PR, or merge.
7. GPU telemetry sampling and Windows service/runtime validation remain incomplete. Systemd deployment and crash/recovery behavior still need explicit operational tests.

## 6. Development plan — critical path
P0: Make the OS sandbox available and verify its isolation, filesystem/network policy, resource limits, cancellation and cleanup with negative tests. Do not enable arbitrary code execution before this gate passes.
P0: Reconcile the installed service unit and binary with the repository version; make health/control access intentional and least-privilege; test restart, watchdog, crash recovery and state permissions. Deployment changes require a controlled installation window.
P1: Add a reviewed engineering handler lifecycle: task contract -> isolated worktree/branch -> bounded patch -> diff/security/protected-path checks -> build/tests -> independent QA -> evidence report. Unknown operations must remain denied.
P1: Integrate a permissioned LLM Gateway and shared project memory/RAG for issue analysis and planning; keep model output untrusted and tool permissions separate.
P1: Add a read-only GitHub adapter for repository, issues, PR and CI inspection. Only after isolated patch verification, add controlled branch/PR creation; keep merge and release behind explicit approval.
P2: Add durable backup/restore drills, idempotency contracts for side effects, dead-letter/quarantine, secrets/PII scanning, dependency/SBOM/license checks, telemetry and Windows validation.
P2: Run staging/shadow soak tests for 7–14 days and fault-injection tests before claiming 24/7 production readiness.

## 7. Safety boundaries
Do not modify MHR-126, skeleton/bone hierarchy, anatomy, muscles, tendons, skin weights, facial rig or deformation assets without dedicated compatibility checks and explicit approval. Do not autonomously write ECU calibrations, flash firmware, clear vehicle faults, or operate vehicle actuators. No direct main/release changes, production deployment, or GitHub publication were performed.

## 8. Audit conclusion
The current state is a tested C++ runtime and policy-gated planning foundation with a working read-only audit path. It is not yet a full autonomous coding agent and is not yet verified for 24/7 production. The main blockers are host-level sandbox availability, divergence between installed and source versions/service configuration, and missing LLM/GitHub/patch-verification integrations.