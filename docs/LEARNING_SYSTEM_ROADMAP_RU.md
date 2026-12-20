# AutoMindAI — Learning, Knowledge and Sandbox System

**Status:** Architecture requirements / planned work. This document does not claim that the features below are implemented.

## 1. Goal

Add a controlled self-improvement subsystem to AutoMindAI. It should acquire and maintain technical knowledge, learn to work with programming languages and development tools, evaluate its own answers and code, and propose safe updates. It must remain useful on modest hardware and must not destabilize the running application.

The first release is a foundation for post-launch development. Do not delay the initial application launch waiting for autonomous model training.

## 2. Functional requirements

### 2.1 Programming-language learning

- Build and maintain learning profiles for programming languages, frameworks, build systems, APIs and development tools.
- Initial priority: C++20/23, Python, CMake, Qt/QML, Unreal Engine C++, C#, JavaScript/TypeScript, SQL, Bash and PowerShell. Extend the catalogue as new ecosystems are encountered.
- For each topic, store versioned documentation references, examples, compatibility notes, known pitfalls and verified test cases.
- Learn through documentation retrieval, code analysis, small exercises, compilation, tests and review of failures.
- Detect language and tool versions before applying knowledge. Prefer official documentation and primary sources.
- Do not claim to know or support every language/tool until the relevant knowledge and validation coverage exist.

### 2.1.1 Experimental language candidate: Rattle / AnTT

- Track Anthropic's Rattle language and its accompanying AnTT proof assistant as an optional research candidate for the self-improvement and verified-code workflow.
- Official upstream: https://github.com/anthropics/rattle. Verify the repository, exact revision, licence and current project status again before every integration attempt.
- Rattle is a research preview, not a production dependency. Its upstream status states that it is not maintained and is not accepting contributions; it has known verification gaps and has not undergone a security audit.
- Do not make Rattle a required build dependency, runtime dependency or replacement for C++20/23, Python, CMake or the existing Unreal Engine toolchain.
- Future evaluation is gated on a reproducible build in an isolated Linux x86-64 sandbox, independent review of the threat model and proof boundaries, licence/dependency audit, compiler and AnTT tests, and documented compatibility constraints.
- Initially evaluate Rattle in small, isolated algorithms and proof-of-concept modules. Candidate areas include deterministic geometry/math utilities and other code with precise preconditions and postconditions.
- During pre-launch development, Rattle may analyze and prepare proposed patches for any project area, including avatar skeletons, skin weights, muscle/tendon attachment data, geometry and production code. The development workflow may apply, commit and merge validated changes after review and successful project checks, subject to the repository's normal engineering safeguards.
- The mandatory creator-approval gate described below is **inactive during development**. It becomes effective only after the creator explicitly confirms that AutoMindAI has completed a successful launch and entered Production. A build compiling, a test suite passing, or a development/demo run alone does not activate the Production gate.
- After Production activation, every change to project code, assets, skeleton/rig data, skin weights, muscle/tendon attachment data, geometry, configuration, permissions or production behavior requires the creator to inspect and explicitly approve the exact diff before it can be applied, merged, activated or deployed. Silence, automated test success, another AI's approval or approval of a different diff do not count.
- Production approval is bound to the reviewed commit/diff. If the patch changes after approval, the changed version requires a new creator review and approval. Without approval, keep the candidate isolated and inactive; do not write it into production assets or the running application.
- Compare verified candidates against the existing C++ implementation for correctness, performance, resource use and maintainability. Keep C++ as the production implementation unless measured results justify a separately approved integration.
- Reassess upstream maintenance, supported targets, security findings and ecosystem maturity before each milestone. If Rattle remains unmaintained or its proof assumptions are unsuitable, retain it as documented research only and evaluate maintained formal-verification alternatives.

### 2.2 Model improvement

- Separate knowledge-base updates, prompt/policy updates, tool improvements, adapters/LoRA experiments and base-model replacement.
- Do not attempt to retrain a foundation model from scratch on the user's PC.
- The system may propose fine-tuning or model updates only when hardware, dataset rights, quality metrics and rollback space are sufficient.
- Every candidate update must pass a benchmark suite, regression tests, safety checks and resource checks before activation.
- Keep the currently working model and configuration as a rollback target. Use versioned, atomic activation; failed updates revert automatically.
- Never overwrite model weights or production configuration while they are in use.

### 2.3 Knowledge acquisition from the Internet

- Provide scheduled and on-demand web research, documentation indexing and knowledge refresh.
- Record source URL, title, publisher, retrieval time, publication/version date when available, content hash, licence/usage notes and confidence.
- Prefer official documentation, standards, release notes and primary technical sources; corroborate important claims.
- Detect duplicate, superseded, withdrawn and version-incompatible documents.
- Treat web pages, downloaded files, code samples and model outputs as untrusted input. Never execute downloaded code automatically.
- Respect copyright, licences, robots/access restrictions, rate limits and provider terms. Store concise summaries and permitted metadata where full-text retention is not allowed.
- Keep an offline knowledge cache for previously verified material.

### 2.4 Consulting other AI systems

- Support optional provider adapters for other configured AI services or local models.
- Consult another model when confidence is low, sources conflict, a task fails repeatedly or the user requests a second opinion.
- Send only the minimum task context required. Never send credentials, private memory, personal data, source files or diagnostic data to an external provider without explicit policy/consent.
- Preserve provider identity, request time, returned answer and citations/provenance.
- Treat external model responses as suggestions, not truth. Cross-check claims and test code before accepting them.
- Avoid uncontrolled model-to-model loops; enforce provider, token, time and cost limits.

### 2.5 Memory and knowledge retention

- Maintain distinct stores for user-approved personal Memory, technical Knowledge, episodic task history, source documents and derived indexes/caches.
- Capture useful interaction/task history according to configurable retention rules; do not silently turn every statement into a permanent personal fact.
- Ask for approval before creating or changing personal Memory. Provide search, export, correction and deletion controls.
- Exclude credentials, authentication tokens, private keys and other secrets from memory and training datasets.
- Store provenance, timestamps, version, confidence and retention class for each record.
- Treat vector/embedding indexes as rebuildable caches; canonical records remain the source of truth.

### 2.6 Cache and stale-data maintenance

- Track cache size, last access, source version, expiry and whether an item can be regenerated.
- Clean temporary files, expired downloads and rebuildable caches using bounded quotas.
- Mark outdated or conflicting knowledge as stale first. Prefer revalidation, supersession or archival over immediate deletion.
- Delete canonical knowledge only under a retention policy and after backup/integrity checks; never delete user files or project source assets as cache cleanup.
- Log every cleanup operation and provide a recovery window for reversible removals.

## 3. Isolated learning sandbox

The learning subsystem must execute experiments outside the main application process.

- Initial sandbox storage quota: **2 GiB**. This is a disk-space quota, not a 2 GiB RAM reservation.
- Expand storage adaptively on the installation drive only when free-space and safety thresholds permit. The user must be able to set a hard maximum or disable expansion.
- Keep a configurable free-space reserve for the operating system and application. Stop downloads/builds before the reserve is crossed.
- Use per-task CPU, RAM, disk, process-count and execution-time limits.
- Run code in disposable containers or OS-level restricted environments. Default network access is disabled; enable it only for a specific approved research/download task.
- Mount project source read-only by default. Write experiments to a separate workspace. No access to credentials, browser profiles, personal folders, production databases or hardware-control interfaces.
- Do not allow sandbox code to modify the host OS, drivers, startup settings, firewall, security tools or production application.
- Scan and verify downloaded archives, pin dependency versions and record software licences.
- Destroy temporary environments after completion while retaining approved artifacts, logs and test reports.

If the host platform cannot provide a reliable isolation boundary, disable code execution and use read-only analysis until a supported sandbox backend is available.

## 4. Proposed architecture

- `LearningOrchestrator`: schedules learning and review jobs; coordinates lifecycle and cancellation.
- `KnowledgeIngestionService`: web retrieval, parsing, provenance, deduplication and freshness checks.
- `ProgrammingLanguageCatalog`: language/framework/tool profiles and version compatibility.
- `SandboxManager`: creates isolated workspaces, applies quotas and destroys temporary environments.
- `ExperimentRunner`: executes approved builds/tests and captures reproducible results.
- `ModelEvaluationService`: benchmarks candidate models/prompts/adapters against fixed regression suites.
- `ModelRegistry`: stores immutable model versions, manifests, checksums and activation/rollback state.
- `PeerAIProviderRegistry`: optional external/local model adapters with privacy and budget policies.
- `KnowledgeLifecycleManager`: expiry, stale marking, archival, backup and safe cache cleanup.
- `LearningAuditLog`: append-only record of sources, actions, resource use, test results and decisions.

Integrate with the existing resource governor and AI task scheduler. Reuse existing memory/knowledge and semantic-memory components rather than creating duplicate stores. Keep the existing chat engine and avatar systems operational if learning is disabled or unavailable.

## 5. Resource policy

- Start with a 2 GiB sandbox disk quota; expand only within the configured maximum and free-space reserve.
- Read current hardware/storage telemetry before scheduling work.
- Foreground chat, voice and diagnostic workflows take priority over background learning.
- Pause or reduce learning during low memory, thermal pressure, battery saver, low disk space or active high-priority diagnostics.
- Never interpret unknown hardware telemetry as unlimited capacity.
- Download large models only after displaying required disk/RAM/VRAM and obtaining user approval.

## 6. Learning and update lifecycle

1. Identify a knowledge gap or outdated dependency.
2. Form a bounded learning task and acceptance criteria.
3. Retrieve sources and record provenance/licensing.
4. Create an isolated sandbox workspace.
5. Analyze, implement or test a candidate change.
6. Run unit, integration, security and regression checks.
7. Compare results with the current baseline.
8. Produce a report including resource use, sources, failures and limitations.
9. Keep the candidate inactive until all gates pass.
10. Before the successful launch, apply validated development changes through the normal branch/PR workflow; run the required tests and review failures before merging. After Production activation, keep every candidate inactive until the creator approves the exact diff and verification report.

Autonomous learning may update its private knowledge index under the retention and provenance rules above. **Before successful launch, creator approval is not a mandatory gate for ordinary development changes:** AutoMindAI may analyze, implement, test, commit and merge changes through the normal engineering workflow, provided changes are isolated, reviewed, validated and reversible. **The mandatory creator-approval gate activates only when the creator explicitly declares the project successfully launched and in Production.** A successful build, passing CI, or a demo run alone is not sufficient. From that activation point onward, no change to code, tests, build files, dependencies, model weights, configuration, permissions, project assets, avatar anatomy/rigging or production behavior may be applied, merged, activated or deployed without the creator's explicit approval of the exact diff after reviewing the verification report. Approval is commit/diff-specific; any subsequent patch change requires renewed approval. Automated CI, tests, AI review or previous approval cannot substitute for it. External data sharing and destructive retention actions continue to require explicit authorization.

## 7. Security and acceptance criteria

- Sandbox escape tests and permission-boundary tests pass on each supported platform.
- Disk quota and free-space reserve are enforced under concurrent workloads.
- Network-disabled mode is verified; approved network tasks are allowlisted and logged.
- No secrets or unapproved personal data enter prompts, datasets, logs or external provider requests.
- Knowledge records have provenance and freshness state; stale records are not silently treated as current.
- Candidate model/code updates pass fixed quality, safety and regression benchmarks.
- Failed update activation rolls back to the last known-good version.
- Cleanup never removes canonical user/project data and is auditable.
- Learning can be disabled without breaking chat, voice, memory, diagnostics or avatar operation.

## 8. Delivery phases

**Phase A — after initial launch:** inventory existing memory, semantic index, resource governor and scheduler; define interfaces and tests; add sandbox storage manager and audit manifest.

**Phase B:** implement isolated read-only research ingestion, provenance, freshness checks and cache accounting.

**Phase C:** implement language/tool learning profiles and sandboxed code exercises/build/test workflows.

**Phase D:** implement peer-AI consultation adapters with strict privacy, source and budget controls.

**Phase E:** implement candidate model evaluation, version registry, staged activation and rollback.

**Phase F:** implement retention review, stale knowledge archival, safe cache cleanup and user-facing controls.

