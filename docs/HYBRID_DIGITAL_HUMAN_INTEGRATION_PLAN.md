# Hybrid Digital Human Integration Plan

Status: preparation only; no production renderer or third-party source has been integrated by this document.
Target: Windows 10/11 x64 first, with the existing portable C++20 core retained.

## 1. Product decision

AutoMindAI will have one assistant identity and one application workflow. The digital human is an optional presentation subsystem; it must never become a dependency of diagnostics, conversation orchestration, backups, or ECU safety controls.

The target experience is a highly realistic, responsive digital human rather than a cartoon fallback. When hardware is constrained, reduce rendering cost while preserving the same character identity, proportions, materials, and visual style. If real-time 3D cannot be sustained, fall back to a high-quality still portrait or the normal chat panel, not a stylized/cartoon character.

## 2. Existing repository baseline (verified from current main documentation/source)

- C++20 core and Qt Quick desktop shell.
- Local-first OpenAI-compatible chat provider; Ollama is the default local endpoint.
- Cloud fallback is optional, disabled by default, and requires explicit user enablement and an environment-provided API key.
- Local conversation history and memory/knowledge stores exist; local chat history is currently documented as readable JSON, so encryption/privacy work remains separate.
- A platform-neutral avatar presentation controller and Qt bridge exist.
- GLB/glTF runtime loading and a rig manifest/validator exist, but imported GLB morph targets, eye bones, hair bones and physics are not yet driven by the current state bridge.
- Voice synthesis has a Canora ONNX adapter and bounded viseme timeline path; real microphone capture and production-grade end-to-end speech alignment remain incomplete.
- The current Qt Quick 3D preview is a procedural/geometric preview, not a production rigged digital human.
- Hardware-aware quality policy exists, but validated GPU temperature/VRAM-pressure/thermal telemetry is not yet a complete cross-vendor capability.

Do not describe planned items below as implemented until code, tests and a target-machine run prove them.

## 3. Component strategy

### AutoMindAI C++20 core — retain as system of record
Owns conversation orchestration, local/cloud provider policy, memory, user consent, security, diagnostics and the stable avatar event/state contract. It must not depend on Unreal Engine, Node.js, a browser runtime, or a specific AI provider.

### Utsuwa — reference implementation, not a source-code dependency by default
Study its local-first companion architecture, provider abstraction, memory UX and voice interaction patterns. Its package metadata declares AGPL-3.0-or-later. Do not copy, adapt, link, bundle, or distribute Utsuwa code in AutoMindAI until a documented license/compliance decision is approved. A clean-room implementation of general ideas is preferred.

### Amica — reference implementation, selective reuse only after audit
Study its VRM/Three.js avatar interaction, voice pipeline and expression handling. Its LICENSE declares MIT; preserve copyright/license notices for any code actually reused. Audit individual dependencies, assets, model files and bundled media separately. The repository's package metadata and technology stack must be evaluated before selecting any runtime component.

### Unreal Engine / MetaHuman — high-realism renderer candidate
Evaluate Unreal Engine 5 and MetaHuman as an optional renderer for the photorealistic desktop avatar. Treat MetaHuman assets, plugins, runtime distribution and platform rights as separately licensed components; do not assume the engine's license covers every character asset or third-party plugin. The renderer must be replaceable and must not own assistant memory or decisions.

### Existing skeleton, muscles and anatomy
Preserve the current AutoMindAI anatomy catalog, rig manifest, GLB validation and proportion work. Before retargeting, compare the actual source rig against the manifest: bone names, hierarchy, rest pose, units, axes, skin weights, facial morph targets, eye joints and hair joints. Never guess rig-space coordinates or silently deform the approved mesh. Retain provenance for anatomy references and avoid medical-validation claims.

## 4. Proposed runtime architecture

1. Qt desktop shell remains the single user interface and launches/hosts the selected renderer adapter.
2. C++20 core publishes versioned, provider-neutral events: assistant state, text chunks, audio/viseme timing, expression intent, gaze target, gesture intent, user settings and quality profile.
3. Renderer consumes only validated presentation events and reports capabilities, frame time, asset load state and recoverable errors.
4. Local AI remains primary through the existing Ollama/OpenAI-compatible local provider. Cloud models are optional consultants/fallbacks and only receive context when the user has explicitly enabled cloud use.
5. Local memory, account preferences, voice settings and avatar identity remain under AutoMindAI ownership.
6. Vehicle and ECU services remain isolated. Avatar speech, gesture events and model-generated text cannot directly initiate vehicle writes, coding, adaptations or programming.

For an Unreal renderer, begin with a separate optional process and a narrow, versioned IPC boundary (Windows named pipes or authenticated loopback transport). Do not embed the Unreal runtime into the Qt process in the first integration milestone. Validate process lifecycle, crash isolation, authentication, message size limits, timeouts and shutdown behavior before connecting real user data.

## 5. Stable presentation contract

The first adapter contract should contain:
- protocol_version and renderer_capabilities;
- assistant_activity: idle, listening, thinking, speaking, interrupted, error;
- expression: neutral, smile, frown, sad, happy; crying remains explicit/manual only;
- gaze target and blink intent, with bounded values;
- viseme identifier plus audio-clock start/end timestamps;
- gesture intent with a finite allowlisted vocabulary;
- quality profile and requested frame-rate ceiling;
- asset identity/version, load status and structured error code.

All values must be bounded and validated. Unknown protocol versions, malformed payloads, untrusted asset paths and unsupported animation names fail closed. No renderer event is an authorization to access the microphone, camera, filesystem, network or vehicle interface.

## 6. Realism and adaptive quality policy

Keep the same human identity, silhouette, face proportions, skin response and art direction at every quality tier.

- High: full facial rig, high-quality skin/eye shading, detailed hair, shadows and high animation update rate.
- Balanced: reduce render resolution, shadow distance/resolution, hair simulation complexity, secondary physics and non-facial animation rate.
- Low: use mesh LODs, baked lighting/reflections, simpler hair representation, lower render resolution and reduced background frame rate. Preserve facial identity and readable lip-sync.
- Critical: pause or stop real-time 3D rendering and show the approved high-quality portrait/chat UI. Never automatically switch to cartoon/anime styling.

Quality changes must be reversible and hysteresis-controlled to avoid rapid profile oscillation. Do not alter Windows drivers, power plans, BIOS, thermal limits or GPU settings automatically. Do not infer GPU compute support from adapter presence alone.

## 7. Voice and human interaction

Use the existing voice/viseme abstractions as the host contract. Keep audio generation and playback off the GUI thread. Drive mouth motion from validated phoneme/viseme timing when available; waveform amplitude is only a fallback approximation. Add microphone capture only as an explicit permission-gated feature with a visible listening indicator, push-to-talk/stop control, cancellation and no silent recording. Prosody and expression inference must be treated as uncertain presentation hints, not facts about the user.

## 8. Privacy, security and consent

- Local-first operation remains the default.
- Cloud requests require explicit opt-in; show what context is sent and to which provider.
- Camera and microphone access are off until explicitly enabled and visibly indicated.
- Never send raw vehicle files, ECU dumps, personal memory or diagnostic logs to a cloud model without a separate explicit user action.
- Store secrets outside repository files and logs.
- Renderer IPC must be local and authenticated; do not expose an unauthenticated remote control port.
- Treat downloaded models, GLB/VRM assets, plugins and scripts as untrusted until validated.
- Keep renderer crashes isolated from core diagnostics and backup/recovery.

## 9. Integration phases and acceptance gates

### Phase A — repository and asset audit
Inventory current avatar files, open PR dependencies, rig manifest, GLB validator, Qt version, available build workflows and test coverage. Produce a bone/morph compatibility report from the actual candidate asset. No geometry changes.

Gate: all asset paths and dependencies identified; no unsupported rig assumptions.

### Phase B — adapter contract and mock renderer
Add a versioned C++ presentation protocol and deterministic mock renderer. Test bounds, malformed messages, unknown versions, cancellation, renderer disconnect/restart and thread boundaries.

Gate: core and GUI tests pass; no renderer dependency in the core build.

### Phase C — choose rendering route
Compare (1) Qt Quick 3D GLB renderer improvements and (2) separate Unreal/MetaHuman renderer. Measure launch time, memory, VRAM, frame time, lip-sync latency and crash recovery on target hardware. Do not commit to a renderer solely from screenshots.

Gate: documented hardware matrix and licensing review.

### Phase D — rig, face and voice
Connect approved skeleton/skin/morph/eye/hair rig to the renderer. Implement blink, gaze, jaw, visemes and a limited expression set. Add audio-clock synchronization and real microphone tests only after consent controls are complete.

Gate: visual regression captures and measured audio-to-mouth latency on target PC.

### Phase E — adaptive quality and release
Run sustained-load, low-memory, GPU-reset, renderer-crash, offline and cloud-disabled tests. Verify the low-resource fallback preserves the same identity and never switches to cartoon style.

Gate: repeatable Windows build, tests, installation check and rollback instructions.

## 10. Explicit non-goals for this preparation branch

- No third-party source-code import or dependency installation.
- No changes to the existing avatar mesh, skeleton, muscle geometry or rig weights.
- No automatic merge of open anatomy/proportion pull requests.
- No cloud upload of private memory, diagnostic files or ECU data.
- No automatic ECU write/programming functionality.
- No claim that a photorealistic MetaHuman renderer, microphone capture or production lip-sync pipeline is already implemented.

## 11. Immediate next actions

1. Complete review of the anatomy and proportion pull requests and their dependency relationship.
2. Capture exact Qt/CMake/CI versions and identify a reproducible Windows build environment.
3. Add a rig compatibility report tool/test based on the canonical manifest.
4. Draft the versioned renderer protocol and mock implementation in a separate implementation PR.
5. Run the Unreal/MetaHuman licensing and hardware feasibility review before adding engine files or binaries.
