# Avatar Technology Integration Map

**Status:** Research and integration proposal  
**Target:** AutoMindAI (C++20 / Qt core, optional Unreal Engine renderer)  
**Scope:** Human proportions, anatomy, skeleton, skin deformation, body motion, face rig, voice/lip-sync, and AI companion architecture.

## 1. Executive decision

Do not replace the existing AutoMindAI avatar, skeleton, muscle proxies, or Qt application with a third-party project.

Use external projects as component sources and reference implementations. The recommended split is:

- **Ara 3D Gen + MakeHuman assets:** offline source for human body proportions, morph targets, base meshes, and exportable character assets.
- **CMU Graphics Lab Motion Capture Database:** source of motion clips for evaluation and, after retargeting/cleanup, a starter animation library.
- **Unreal Engine / MetaHuman:** production renderer and optional high-fidelity character pipeline, subject to Epic licensing and hardware tests.
- **OpenRigLogic:** native C++ facial DNA/RigLogic technology for MetaHuman-compatible face evaluation where useful.
- **Amica:** MIT-licensed reference for voice, speech recognition, emotion-to-expression, and 3D companion integration patterns.
- **Utsuwa:** AGPL-3.0-or-later reference for local-first memory, provider abstraction, voice orchestration, and companion state. Do not copy its code into a differently licensed/proprietary AutoMindAI distribution without a deliberate AGPL compliance decision.

The result should remain one AutoMindAI product. The renderer is a separate process at first, connected to the C++ core through a versioned, authenticated local IPC contract.

## 2. Source-to-component map

| Source | Reuse / study | AutoMindAI destination | Reuse decision |
|---|---|---|---|
| [Ara 3D Gen](https://github.com/olatunde85/3d-gen) | Morph system, body parameterization, character presets, export pipeline, rigging and animation examples | Offline character asset pipeline and avatar research tools | Study and selectively adapt. Do not embed its TypeScript/Three.js application into the C++ runtime. |
| [MakeHuman asset data](https://static.makehumancommunity.org/about/license.html) | Base mesh, proxies, targets/modifiers, textures and other core graphical assets | Base geometry and morphology library | Candidate asset source under CC0. Keep per-asset provenance and license manifest. MakeHuman application source code has a separate AGPL license; do not confuse source-code licensing with asset licensing. |
| [CMU Motion Capture](https://mocap.cs.cmu.edu/) | Raw motion capture clips and motion categories | Animation test corpus and retargeted motion library | Use under CMU terms. Commercial products may include the data, but the data may not be resold directly, including in converted form. |
| [Unreal Engine / MetaHuman](https://dev.epicgames.com/documentation/metahuman) | High-quality renderer, facial/body animation, Control Rig, IK Rig, body correctives and MetaHuman Animator workflows | Optional high-fidelity renderer and production character pipeline | Use official tools/assets subject to current Epic EULA and asset-specific terms. Do not assume MetaHuman assets are open source. |
| [OpenRigLogic](https://github.com/EpicGames/OpenRigLogic) | DNA reader/writer and optimized native C++ RigLogic runtime | C++ face-rig adapter / MetaHuman DNA evaluation | Candidate for direct technical integration under MIT, with notices retained. MetaHuman DNA/assets still require separate rights review. |
| [Amica](https://github.com/semperai/amica) | Voice/STT/TTS provider wiring, VRM display, emotion engine, expression and lip-sync pipeline | Reference for voice-to-avatar orchestration and provider abstraction | MIT project code may be studied/adapted with notices; separately licensed models, avatars, images and dependencies must be checked. |
| [Utsuwa](https://github.com/JuiceBoxxGames/utsuwa) | Local-first memory, LLM provider abstraction, local/cloud modes, voice scheduling, viseme analysis, companion state and MCP tool boundaries | Reference for AI companion, memory, voice and tool orchestration | AGPL-3.0-or-later. Reference architecture only unless AutoMindAI intentionally adopts and complies with AGPL obligations. |

## 3. What to take in detail

### 3.1 Body proportions and morphology — Ara / MakeHuman

Study and selectively reuse:

- Macro body controls such as height, weight, muscle, age, body proportions and other supported shape parameters.
- Fine-grained targets for head, nose, mouth, eyes, ears, cheeks, chin, torso and limbs.
- Base mesh and proxy-fitting approach for clothing and accessory geometry.
- Export workflow for static, rigged, and rigged-plus-animation GLB/FBX assets.

Ara currently documents 900+ morph targets, 219 detail sliders and 261 animation clips. Exact target names, counts, topology and export behavior must be extracted from the checked-out revision rather than hard-coded from marketing/documentation numbers.

**Integration:** build an offline importer/converter. Normalize morph names, units, coordinate axes, bind pose and skeleton mapping. Store a manifest for every imported asset. Do not put Ara's browser application in the production C++ runtime.

### 3.2 Skeleton and skin weights — Ara as a reference, existing rig as authority

Study:

- Automatic skeleton generation and joint hierarchy.
- Skin-weight generation and normalization.
- Bone naming and hierarchy conventions.
- Animation retargeting and root-motion handling.

Do not replace AutoMindAI's existing skeleton by default. Create an explicit mapping table between source skeletons (Ara/MakeHuman/Mixamo/MetaHuman) and the canonical AutoMindAI skeleton. Preserve extra anatomy, hair, eye and facial controls where required.

Validation must include bone hierarchy, bind pose, joint orientation, influence count, normalized weights, missing/duplicate bones, deformation tests and foot sliding checks.

### 3.3 Muscles and anatomy — keep AutoMindAI's work

Ara/MakeHuman morphology is not a physiological muscle simulation. It changes mesh shape through morph targets and modifiers. It must not be described as a complete muscle or connective-tissue solver.

Keep AutoMindAI's existing muscle and connective-tissue geometry. Use external morphology only to improve body shape and fit. Later, if required, add anatomically informed corrective shapes and deformation constraints, but do not claim biomechanical accuracy without validation.

### 3.4 Body movement — CMU clips + Ara retargeting + Unreal animation systems

Use CMU motion clips as a test and starter corpus for:

- Idle, standing, walking, running and turning.
- Sitting, standing up, reaching and everyday gestures.
- Weight shifts and simple conversational gestures.

Pipeline:
1. Import the original motion with source metadata.
2. Convert units and coordinate axes.
3. Retarget to the canonical AutoMindAI skeleton.
4. Clean foot contacts, root motion and joint limits.
5. Compare the retargeted result against the source.
6. Export a versioned FBX/animation asset for Unreal.
7. Keep original source files and conversion settings for reproducibility.

CMU allows inclusion in commercial products but prohibits direct resale of the data, including converted data. Do not sell the motion library as a standalone asset pack.

### 3.5 Face and facial deformation — OpenRigLogic / MetaHuman

Use OpenRigLogic where MetaHuman DNA and runtime facial evaluation are required. It provides native C++ DNA and RigLogic libraries; it is not itself a ready-made human model or a general-purpose face generator.

Use Unreal/MetaHuman for:
- Facial Control Rig and facial animation workflows.
- Body correctives and high-quality deformation.
- Eye, head and face animation.
- MetaHuman Animator capture workflows where suitable.

Do not assume that a MetaHuman asset or DNA file inherits the MIT license of OpenRigLogic. Review the current Epic license and the specific asset terms before distribution.

### 3.6 Voice, lip-sync and expressions — Amica / Utsuwa as references

From Amica, study the separation of:
- Chat / intent handling.
- Speech recognition and voice activity detection.
- TTS provider selection.
- Emotion-to-expression mapping.
- Audio-driven avatar mouth animation.

From Utsuwa, study:
- Local-first memory and provider abstraction.
- Local and cloud model selection.
- Sentence/segment-based speech scheduling.
- Audio-analysis-driven visemes.
- Companion mood/state and gesture events.
- Explicit tool permission boundaries.

Do not copy Utsuwa source code into AutoMindAI without resolving AGPL compatibility. Its architecture can be used as a reference. Amica's MIT code is more permissive, but each bundled or downloaded avatar, model, voice and media asset needs its own license review.

## 4. AutoMindAI components to preserve and reconcile

The previous source audit of AutoMindAI identified these existing foundations:

- C++20 / Qt application and avatar controller.
- Avatar rig manifest and GLB morph adapter.
- Eye-gaze controller.
- Avatar quality policy with High / Balanced / Minimal quality levels.
- Viseme timeline and voice foundations.
- Existing skeleton, muscle and connective-tissue proxy geometry.
- Qt Quick 3D preview and a separate Unreal companion prototype.

Important integration blockers:

1. The avatar rig manifest declares 18 required facial morph targets, while the C++ avatar controller and GLB morph adapter expose/map 16. The two cheek-puff channels are not represented consistently. Resolve issue #178 before mapping external face rigs.
2. Eye controls and gaze are separate from the current GLB morph adapter. Keep gaze as an explicit control channel and validate it in the Unreal adapter.
3. Existing muscle/connective-tissue entries are proxy geometry, not a validated physiological simulation.
4. Existing quality policy is a foundation, not proof of production-quality adaptive rendering. Verify real frame-time and VRAM behavior on target hardware.
5. Voice/viseme timeline foundations exist, but production end-to-end microphone/STT/TTS/lip-sync still needs integration and testing.

Do not silently discard any required morph, bone, eye or gesture channel during import.

## 5. Target architecture and data flow

AutoMindAI Qt / C++20 Core:
- Local AI, memory and provider selection.
- Voice input / STT / TTS orchestration.
- Avatar state and emotion.
- Canonical skeleton + morph contract.
- Security, permissions and privacy policy.
- Renderer IPC client.

Versioned, authenticated local IPC.

Unreal Engine Renderer Process:
- MetaHuman / approved character assets.
- Skeleton and animation retargeting.
- Facial rig / OpenRigLogic where applicable.
- Eyes, gaze, expressions and gestures.
- Audio-driven lip-sync.
- Adaptive render-quality profiles.

Offline Asset Pipeline:
- Ara / MakeHuman morphology and mesh exports.
- CMU motion capture source + provenance.
- Canonical skeleton conversion.
- GLB / FBX validation.
- Versioned asset manifests.

The renderer IPC contract should carry named, versioned data rather than positional arrays:

- schema_version
- avatar_id, asset_version
- assistant_state
- speech_text and timestamped audio/viseme events
- named morph_weights
- named bone_pose or animation clip + normalized playback time
- expression, gaze_target, gesture
- quality_profile
- explicit stop, pause and error events

The C++ core remains authoritative for privacy, permissions, AI provider choice and diagnostic-file handling. The renderer must not receive ECU/EEPROM contents or unrelated personal data.

## 6. Adaptive rendering requirements

Keep the existing quality policy and connect it to measured renderer telemetry.

- **High:** full-quality character, hair, shadows, body correctives and facial animation.
- **Balanced:** reduce expensive shadows, hair complexity, texture pool and secondary effects.
- **Minimal:** lower render resolution and animation update frequency while preserving realistic proportions and facial identity.
- **Critical:** stop the 3D renderer and show a static realistic portrait plus normal chat/voice UI. Do not switch to a cartoon model.

The renderer reports frame time, GPU memory pressure, device loss and thermal/performance signals. The core chooses the profile. Test thresholds on real target GPUs; do not infer them from GPU model name alone.

## 7. Recommended implementation order

| Priority | Work item | Exit condition |
|---|---|---|
| P0 | Resolve manifest 18 vs adapter 16 morph mismatch (issue #178) | One canonical named morph contract; tests for required/optional/missing/duplicate channels and non-finite values |
| P1 | Freeze canonical skeleton and facial control schemas | Versioned mapping documents; no silent channel loss |
| P2 | Build Ara/MakeHuman offline asset importer | Reproducible GLB/FBX export with asset provenance and license manifest |
| P3 | Import one neutral test character and compare proportions | Visual review and geometry/rig validation; existing anatomy untouched |
| P4 | Retarget a small CMU motion test set | Walk, idle, turn and gesture tests pass without obvious foot sliding or broken joints |
| P5 | Connect Unreal renderer to C++ core | IPC versioning, reconnect, timeout, shutdown and error tests pass |
| P6 | Add face rig and eye/gaze adapter | Required face, eye and jaw channels validated on the test character |
| P7 | Connect STT/TTS, viseme timeline, emotion and gestures | End-to-end spoken response with synchronized mouth and expression |
| P8 | Adaptive quality and fallback | Measured performance profiles; realistic portrait/chat fallback |
| P9 | License and release audit | All code, assets, models, voices and motion clips have recorded provenance and allowed use |

## 8. Required automated and manual tests

- Asset import: malformed GLB/FBX, missing textures, invalid skeleton, duplicate bones, wrong coordinate system.
- Morphs: required/optional channels, unknown names, duplicate names, clamping, NaN/Inf, deterministic mapping.
- Rig: bind pose, normalized weights, joint hierarchy, extreme poses and deformation artifacts.
- Motion: root motion, foot contact, turning, sitting, transitions and retargeted scale.
- Face: jaw, visemes, blink, gaze, cheek, brow and expression composition.
- IPC: schema mismatch, stale renderer, crash/restart, timeout, invalid payload and authentication.
- Performance: frame time, VRAM, CPU, temperature, renderer shutdown and Critical fallback.
- Privacy: no diagnostic dump, EEPROM/Flash file or private memory leaves the machine without explicit consent.
- License: machine-readable asset manifest with source URL, version/commit, license, attribution and permitted distribution.

## 9. License and provenance register

Every third-party component must be recorded before merging or shipping:

| Item | License / restriction | Required action |
|---|---|---|
| Ara application code | MIT | Preserve copyright and license notice for copied code |
| MakeHuman core graphical assets | CC0 | Record source and asset version; check individual non-core asset packs |
| MakeHuman application source | AGPL | Do not copy source code into AutoMindAI without a separate AGPL decision |
| CMU motion capture | CMU database terms | May be included in commercial products; do not resell raw or converted dataset directly |
| OpenRigLogic | MIT | Preserve notice; separately review MetaHuman DNA/model rights |
| Amica main code | MIT | Preserve notice; review third-party dependencies and media/assets individually |
| Utsuwa | AGPL-3.0-or-later | Architecture reference unless AGPL compliance is intentionally adopted |
| Unreal Engine / MetaHuman | Epic terms / asset-specific terms | Review current EULA, distribution and runtime conditions before release |

## 10. Decision

**Recommended path:** Ara/MakeHuman for offline body morphology and source assets; CMU for motion test data; OpenRigLogic and MetaHuman for face/renderer capability; Amica for voice-expression integration patterns; Utsuwa for local-first memory/provider architecture.

Preserve AutoMindAI's existing anatomy and C++/Qt core. Do not merge third-party applications wholesale. Implement the integration as small, testable adapters and an offline asset pipeline, with Unreal as a replaceable renderer process.

This document is an integration plan, not a claim that the components have already been ported, built together, or passed runtime tests.
