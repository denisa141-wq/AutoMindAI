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

## AutoMindAI compatibility observations

The current project is a C++20/Qt application, not a Svelte/React application. Utsuwa and Amica should therefore not be integrated as complete replacement front ends. The preferred architecture is a stable C++ presentation contract with optional renderer adapters.

Current repository documentation states:
- A platform-neutral avatar presentation controller and Qt bridge exist.
- GLB/glTF loading and a rig manifest/validator exist.
- The imported GLB facial morphs, eye joints, hair joints and physics are not yet fully driven by the state bridge.
- The current geometric preview is not a production rigged digital human.
- Voice/viseme foundations exist, but microphone capture and production-grade end-to-end lip sync remain incomplete.
- Local Ollama is the default provider; cloud fallback is explicitly optional and disabled by default.

## Decision record

Approved direction for preparation:
- Preserve AutoMindAI C++20 core, Qt shell, local-first provider policy and existing anatomy assets.
- Study Utsuwa and Amica as references; do not import their full applications.
- Evaluate Unreal/MetaHuman as an optional photorealistic renderer.
- Maintain a high-quality still portrait/chat fallback rather than a cartoon avatar when hardware is insufficient.
- Do not merge or modify existing anatomy/proportion work as part of this audit.
