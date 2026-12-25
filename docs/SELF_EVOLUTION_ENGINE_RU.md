# Self-Evolution Engine — runtime/resource gate

The desktop runtime publishes an atomic schema-version-2 `runtime-status.json` heartbeat every five seconds to the evolution state directory. The default directory is `~/.automindai/evolution`; `AUTOMINDAI_EVOLUTION_STATE_DIR` can override it. The Python daemon must use the same path through `--state` or the same environment variable.

The Python gate accepts work only when the heartbeat is fresh (15-second maximum age), the app is active and configured, there has been no user input for 60 seconds, no chat/diagnostic work is active, ResourceGovernor reports normal pressure, and the selected RuntimeProfile explicitly permits heavy background work. That permission additionally requires known CPU load at or below 25%, at least 4 GiB free RAM, at least 1 GiB free dedicated GPU memory, normal thermal state, external power, and battery-saver telemetry confirming it is off. Unknown hardware/resource state fails closed. The heartbeat is atomically published and read with symlink, file-type, size, timestamp, and schema validation.

The heartbeat is a resource-scheduling signal, not an authorization boundary. Owner approval for source installation remains a separate Ed25519 signature. Namespace sandbox availability must be verified independently on Linux/WSL2 before starting the evolution daemon.


## Imported planning and source-change approval boundary

The APSDS planning model from AutoMindAI DevAgent is integrated as a planner-only component. It accepts caller-supplied proposals in configured mission domains, bounds active goals and resource units, preserves ordered steps, and fails closed when its journal is malformed or redirected through a symlink. Independent evidence provenance and autonomous proposal discovery are not connected in this branch. The planner does not execute processes or invoke tools; execution remains owned by the existing BackgroundJobService and its ResourceTaskScheduler lease.

Protected-risk steps are deliberately non-completable in this integration until a verified owner-signature adapter is connected. The planner's persisted approval flag is not an authorization credential and is rejected during recovery. Do not treat a planner approval state as owner approval.

Source-change approval messages are separately domain-separated Ed25519 payloads bound to the repository, full base and head commit SHAs, SHA-256 of the exact diff, the canonical changed-file list, and the requested operation (apply or merge). The private key remains offline. Missing, malformed, mismatched, or unsupported signatures fail closed; no token fallback exists.

The Python EvolutionDaemon reads the desktop heartbeat before each step and supplies a live pause probe to the trusted step runner. The desktop ChatController now owns the durable BackgroundJobStore and BackgroundJobService and forwards the same in-memory ResourceGovernor decision directly to apply_runtime_context(); it does not re-read its own heartbeat file as an authorization source. The C++ bridge rejects missing or stale resource samples (15-second maximum age), pauses while the app is inactive or the user is interacting, and requires normal pressure plus the existing RuntimeProfile heavy-work permission. The service worker remains stopped until at least one trusted native handler is registered; no placeholder handlers are installed. A live vehicle-diagnostics lifecycle is not connected, so chat activity is not mislabeled as vehicle diagnostics. Process-level watchdog supervision and verified Linux/WSL2 namespace isolation remain separate integration work. The restricted process executor in DevAgent is not a complete security sandbox and is not enabled by this planner integration.


The exact-diff builder records old/new Git file modes, blob sizes and SHA-256 digests, binary classification, text final-newline state, and the SHA-256 of a complete `git diff --binary --full-index` patch. Its final digest binds the canonical metadata and patch bytes; dirty worktrees, unsupported Git objects, invalid commits, and oversized diffs are rejected. The offline approval payload therefore does not depend on a text-only unified diff.

The model-request adapter prefers `CheckpointManager.approval_request(version, action)`. Compatibility with older `approval_message` or one-argument `approval_request` methods is restricted to activation; rollback requires the current action-specific API. The adapter only emits a payload for offline signing and does not sign, activate, or roll back a checkpoint.


The cooperative daemon loop waits for a fresh idle heartbeat before each trusted step, supplies a live pause probe to the step runner, and returns to the wait state when user interaction or resource pressure resumes. Step runners must poll the probe at safe points and persist their checkpoint before pausing. The daemon does not spawn arbitrary commands, force-kill handlers, or bypass the owner-signature gate.


APSDS execution is now bridged to the existing durable `BackgroundJobStore` and `BackgroundJobService`. Only explicitly registered native handlers receive reversible internal steps, and they execute under the existing global `ResourceTaskScheduler` memory lease and cooperative stop token. The bridge records step completion in the planner journal before the durable job transition, handles replay idempotently, and does not enqueue external, irreversible, or safety-critical steps. Those remain blocked until the Ed25519 verifier is wired into the runtime authorization path.


The exact-diff owner-approval verifier recomputes the diff from the current clean Git worktree, confirms that the approved head is the checked-out HEAD and that base is its ancestor, verifies the GitHub origin identity, then checks the Ed25519 signature. A signature for a stale head, another repository, another diff, or another action is rejected. Verification only authorizes the exact operation; it does not itself write files or merge a pull request.


The APSDS bridge requires two distinct trusted callbacks: a step handler and an independent QA verifier. Both receive the cooperative stop token. Planner completion is persisted only after both report success and the stop token remains clear. Durable job workspace identifiers are bounded opaque hashes; the bridge checks every planner step for hash collisions and refuses dispatch if a collision is found. These identifiers are not authorization credentials.
