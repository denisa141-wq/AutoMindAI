# Third-Party Avatar Technology Audit

Audit date: 2026-12-12
Repository: AutoMindAI
Purpose: identify reusable ideas and integration risks for a local-first hybrid digital-human assistant.

## Summary

| Candidate | Verified repository signal | Proposed use | Current decision |
|---|---|---|---|
| Utsuwa | package.json identifies version 0.22.0, Node >=22, Svelte 5, Three.js/Threlte and AGPL-3.0-or-later | Study local-first companion, provider, memory and voice architecture | Reference only; no code import pending license review |
| Amica | LICENSE declares MIT; package.json identifies Next.js/React/Three.js and legacy Tauri 1.x dependencies | Study VRM/Three.js avatar, interaction and voice patterns | Reference only; selective reuse only after dependency/asset audit |
| Unreal Engine / MetaHuman | Candidate high-realism renderer; not yet added to AutoMindAI source tree | Optional separate desktop renderer | Feasibility and licensing gate required |
| Existing AutoMindAI Qt/GLB stack | Current docs describe Qt Quick 3D RuntimeLoader, GLB rig manifest and validator | Preserve as current baseline and fallback renderer | Retain; finish actual rig driving |

## Utsuwa

Verified in upstream package metadata:
- Version: 0.22.0.
- Package manager: pnpm 10.28.2.
- Node engine: >=22.
- Framework/runtime dependencies include Svelte 5, Three.js, Threlte, @pixiv/three-vrm and Tauri 2.
- Declared license: AGPL-3.0-or-later.

Risk and decision:
- AGPL obligations can affect distribution of modified/combined software and network-accessible modified versions. This is a material compliance question, not a reason to assume the project cannot be used.
- Do not copy, adapt, link, bundle or distribute its code before a license review and an explicit project-owner decision.
- General architectural ideas may be independently implemented without copying protected expression/code.

Upstream:
- https://github.com/JuiceBoxxGames/utsuwa
- https://github.com/JuiceBoxxGames/utsuwa/blob/main/package.json
- https://github.com/JuiceBoxxGames/utsuwa/blob/main/LICENSE

## Amica

Verified in upstream files:
- LICENSE declares MIT and names Semper AI and pixiv Inc. (2023).
- package.json identifies a Next.js/React/Three.js application and Tauri 1.x dependencies.
- Its code license does not automatically grant rights to every third-party model, texture, sound, font, dataset or dependency.

Risk and decision:
- MIT code can generally be reused subject to retaining copyright and license notices.
- Audit each dependency, asset, model and media file separately.
- Before importing code, inspect current maintenance state, security advisories, build reproducibility and compatibility with the current C++20/Qt architecture.
- Prefer adapting a narrow, isolated component or independently implementing the required protocol over importing the full web application.

Upstream:
- https://github.com/semperai/amica
- https://github.com/semperai/amica/blob/master/LICENSE
- https://github.com/semperai/amica/blob/master/package.json

## Unreal Engine / MetaHuman

Status:
- Not yet added to the AutoMindAI repository.
- No production MetaHuman asset or tested Unreal build is currently established by this audit.
- Engine, MetaHuman character assets, plugins, sample projects and redistributable runtime components may have distinct license/usage terms.

Required checks before implementation:
1. Confirm target Unreal Engine version against MetaHuman tooling and the intended Windows build pipeline.
2. Review current Epic/MetaHuman license terms for the intended distribution and use.
3. Confirm whether the selected MetaHuman asset can be used in the intended desktop application distribution.
4. Record engine/plugin versions and asset provenance.
5. Measure target PC CPU, GPU, VRAM, RAM, disk footprint, startup time and sustained frame time.
6. Keep the renderer optional and isolated from the C++ core.

Official starting points:
- https://www.unrealengine.com/eula
- https://dev.epicgames.com/documentation/en-us/metahuman

## AutoMindAI source-level findings

The following files were fetched from the current main branch and inspected:

- `assets/avatar_rig_manifest.json`: schema version 3; glTF 2.0; identity profile `automindai_female_primary_v1`; 18 required facial morph names; required head/neck/eye/jaw/hair joints; eye, oral and hair control ranges; muscle and connective-tissue proxy metadata.
- `docs/AVATAR_RIGGING_GUIDE.md`: authoring/export contract for facial morphs and skinned joints.
- `tools/validate_avatar_glb.py`: structural GLB/glTF validator; explicitly does not prove rendered deformation quality.
- `src/avatar/avatar_controller.hpp`: platform-neutral state and facial weights; current facial-weight structure exposes 16 channels.
- `src/avatar/glb_morph_adapter.cpp`: requires and maps 16 morph targets.
- `src/avatar/eye_gaze_controller.cpp`: gaze/blink controller exists.
- `src/runtime/avatar_quality_policy.cpp`: High/Balanced/Minimal quality settings exist; quality selection can disable 3D in critical thermal conditions and does not change Windows power/driver settings.
- `src/voice/viseme_timeline.cpp`: phoneme/viseme timeline implementation exists.
- `qml/Avatar3D.qml`: Qt Quick 3D preview exposes facial, eye, hair and motion properties.

### Confirmed contract discrepancy — fix before rig integration

The schema-v3 rig manifest lists 18 required morph targets, including `cheekPuffLeft` and `cheekPuffRight`. The current C++ `FacialMorphWeights` structure and `GlbMorphAdapter` require/map only 16 targets and do not expose the two cheek-puff channels.

This means the asset validator/manifest and runtime binding contract are not fully aligned. Before connecting any production GLB, establish one canonical list and explicitly decide whether cheek-puff targets are required, optional, or unsupported. Update the manifest, validator, C++ weights/adapter and regression tests together. Do not silently drop the two channels or weaken validation without an explicit decision.

### Additional integration gaps

- The rig manifest describes eye controls, but the inspected GLB morph adapter only maps morph weights; eye-joint/gaze control needs a separate renderer adapter and must be validated against actual imported nodes.
- The rig manifest's muscle and connective-tissue entries describe proxy geometry and explicitly disclaim production anatomical simulation or medical validation.
- The Qt Quick 3D scene exposes presentation properties, but repository design documentation states that imported GLB morphs, eye bones, hair bones and physics are not yet fully driven end-to-end.
- The adaptive quality policy is already a useful base: it changes resolution, texture pool, shadows, effects, animation rate and hair representation; at critical thermal state it disables 3D. The renderer adapter must preserve the same visual identity and use a high-quality portrait/chat fallback rather than a cartoon style.

These findings are a source audit, not a build or visual validation. No target GLB was imported or rendered during this audit.

## Decision record

Approved direction for preparation:
- Preserve AutoMindAI C++20 core, Qt shell, local-first provider policy and existing anatomy assets.
- Study Utsuwa and Amica as references; do not import their full applications.
- Evaluate Unreal/MetaHuman as an optional photorealistic renderer.
- Maintain a high-quality still portrait/chat fallback rather than a cartoon avatar when hardware is insufficient.
- Do not merge or modify existing anatomy/proportion pull requests as part of this audit.
