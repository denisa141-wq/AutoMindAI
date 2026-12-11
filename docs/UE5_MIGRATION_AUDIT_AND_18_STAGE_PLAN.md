# AutoMindAI — UE 5.6 avatar migration audit

**Audit basis:** repository `main` at the time this document was added. This is a source-level audit; a native Unreal build is not claimed unless the dedicated UE 5.6 runner reports success.

## Decision

Do not rewrite AutoMindAI. Keep the existing Qt/C++ desktop application as the host and diagnostic control plane. Keep AI conversation, persistent memory, ECU/OBD diagnostics, voice/STT/TTS, backups, settings, security and data services in their existing modules. Unreal Engine 5.6 is the dedicated real-time 3D presentation process, connected through the existing authenticated loopback WebSocket protocol.

This matches the existing plugin README and current source layout. It avoids duplicating application logic in Unreal and keeps the diagnostic application usable if the 3D process is unavailable.

## Existing Unreal implementation found

- `Unreal/AutoMindAICompanion/AutoMindAICompanion.uplugin` — runtime plugin descriptor.
- `Unreal/AutoMindAICompanion/Source/AutoMindAICompanion` — C++ plugin module.
- `UCompanionClientSubsystem` — WebSocket client, host-issued session, protocol envelope, sequence checks, reconnect and bounded message handling.
- `UAvatarFaceAnimationComponent` — rig-independent facial input, gaze, blink and speech articulation.
- `UEmotionAvatarComponent` — eight semantic emotion channels.
- `UFaceCurveDriverComponent` — face-curve bridge intended for MetaHuman Face Animation Blueprint integration.
- `UEyeOpticsMaterialComponent` — configurable eye material parameters.
- `Unreal/AutoMindAICompanionSample` — minimal UE 5.6 sample project.
- `Build-UE56.ps1` and `.github/workflows/ue56-native-validation.yml` — native build path, requiring a self-hosted Windows runner with UE 5.6 installed.
- Existing voice documentation describes Russian STT/TTS, phoneme alignment, viseme timeline and Unreal packet streaming.

## Existing non-Unreal application to preserve

- Qt desktop host and its existing C++ core.
- AI provider abstraction and conversation engine.
- Explicit-consent memory and knowledge stores.
- Diagnostic and ECU-related modules.
- Voice provider abstraction, local Whisper STT, TTS adapters and audio playback.
- Backup, recovery, security, configuration and synchronization modules.
- Existing WebSocket host and protocol contract.

No module in these areas should be removed or rewritten merely to introduce Unreal rendering. Integration changes must be additive and retain offline/failure behavior.

## Audit findings and constraints

1. The repository already has a UE 5.6 companion plugin and sample project; migration is an integration and productionization task, not a greenfield rewrite.
2. The current sample actor is explicitly a primitive test avatar. It is not the final human character.
3. The plugin's facial components are mostly rig-independent, but actual MetaHuman curve names and Face Animation Blueprint wiring must be verified against the selected MetaHuman asset. Do not assume generated GLB morph names equal MetaHuman controls.
4. The repository has a native UE build script and self-hosted workflow. GitHub-hosted CI cannot compile Unreal unless an engine installation is provided. Report native compile status only from a real UE 5.6 runner.
5. The repo documentation describes the Qt application as host and Unreal as presentation-only. Keep that boundary unless a separate, explicit product architecture decision changes it.
6. No licensed MetaHuman character source asset has been verified in the repository. Do not commit licensed character data or claim MetaHuman fidelity until a permitted asset is supplied and tested.
7. Android is not validated by the existing Win64 build. Mobile rendering, supported MetaHuman asset path, packaging and performance require a separate device-oriented acceptance phase.

## 18-stage implementation and verification plan

### Phase A — preserve and map existing systems
1. Freeze the current Qt host, diagnostic modules, memory, voice, backup and security interfaces as compatibility baselines.
2. Map all Qt-to-companion WebSocket message types, payload schemas, sequence/session rules and reconnect behavior.
3. Map emotion, gaze, facial curve, speech audio and viseme data from the voice pipeline to Unreal public APIs.
4. Add protocol contract tests on both host and Unreal sides; reject malformed, oversized, stale-session and out-of-order messages.

### Phase B — make Unreal a production presentation client
5. Build the plugin and sample project on a real UE 5.6 Windows runner; capture logs and compiler version.
6. Separate test-avatar code from production avatar interfaces; keep the primitive actor as a development fixture only.
7. Add a MetaHuman adapter that maps semantic facial signals to the exact selected rig's supported curves/controls.
8. Wire the adapter into the actual MetaHuman Face Animation Blueprint and verify evaluated curves in PIE.
9. Integrate Russian viseme timing with the selected MetaHuman rig, including coarticulation and fallback behavior.
10. Connect the existing TTS audio stream to Unreal playback with turn IDs, chunk ordering, cancellation and synchronization; Qt host remains authoritative.
11. Verify all eight emotions affect facial expression and, where supported, voice/style/body behavior without overriding speech animation.
12. Add avatar asset/profile selection and persist only user settings/asset references, not licensed assets.

### Phase C — reliability, security and user experience
13. Test startup/shutdown, missing Unreal process, reconnect, token rejection, host restart and offline fallback.
14. Profile CPU/GPU/memory, frame pacing, shader compilation, startup time and long-session stability on target Windows hardware.
15. Add safe update/version compatibility checks between Qt host and Unreal companion protocol.
16. Create an Android-specific feasibility branch only after the actual character asset and supported UE mobile rendering path are confirmed; build/package and test on physical hardware.

### Phase D — release gates
17. Run full regression tests for existing Qt/core/diagnostics/voice/memory/backup/security plus Unreal native build and integration tests.
18. Produce a release audit: test evidence, known limitations, asset licensing status, Windows and Android performance, rollback plan. Merge only after all required gates pass.

## Acceptance gates

- Existing desktop application still builds and starts without Unreal.
- Diagnostic, memory, voice, backup and security tests remain green.
- Unreal companion can connect only to the trusted loopback host using a per-launch token.
- Protocol tests cover malformed data, replay/order violations, session changes and disconnect/reconnect.
- Native UE 5.6 Development and Editor targets compile on the designated runner.
- Actual MetaHuman asset is tested in PIE; a primitive sample or GLB preview does not satisfy this gate.
- Russian speech test phrases show synchronized facial animation on the actual rig.
- Android is marked unverified until a packaged build is run on a physical supported device.
- No PR is merged solely because static tests pass; visual and target-hardware acceptance are separate gates.

## Current status

**Source audit:** completed for the plugin, sample project, build script, UE workflow, voice integration documentation and memory integration documentation.

**Native UE compile:** not verified in this audit.

**MetaHuman asset / Blueprint:** not verified as present.

**Android runtime:** not verified.

**Next engineering action:** inspect and test the current Qt↔UE protocol and facial-curve bridge, then run the native UE 5.6 build on the configured self-hosted runner before changing production code.
