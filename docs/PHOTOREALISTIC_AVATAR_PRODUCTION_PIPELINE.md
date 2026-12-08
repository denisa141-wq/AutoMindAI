# AutoMindAI — production pipeline for the photorealistic assistant avatar

Search key: **AUTOMINDAI_AVATAR_VISUAL_REFERENCE**

## Goal

Replace the current procedural/stylized placeholder with a production-quality rigged digital human matching the approved reference images. The approved visual specification is in [AVATAR_VISUAL_REFERENCE.md](AVATAR_VISUAL_REFERENCE.md).

The current Blender-generated GLB is a functional integration test asset only. It must not be described as photorealistic or production-ready.

## Architecture decision

Use a dedicated Unreal Engine 5 avatar runtime as the high-fidelity rendering/animation process, while keeping the existing Qt/C++ AutoMindAI desktop application as the primary shell.

Communication boundary:
- Qt/C++ remains the owner of assistant state, chat, memory, tools, diagnostics and permissions.
- A small versioned local IPC interface (initially localhost WebSocket or named pipe) sends avatar commands and receives runtime status.
- UE5 owns rendering, skeletal animation, facial animation, materials, hair/cloth simulation and camera composition.
- The Qt shell must remain usable if the UE5 process is unavailable; show a clear fallback status rather than silently pretending the photorealistic avatar is loaded.

Do not attempt to embed the full Unreal runtime inside the Qt process as the first integration step. Use a separate process to isolate GPU/runtime failures and simplify packaging.

## Asset strategy

Preferred options, in order:
1. A properly licensed MetaHuman or equivalent production digital-human asset, if the required UE version, platform and project license permit its use.
2. A custom commissioned/sculpted human asset with explicit rights to modify, distribute and use in the application.
3. A technically valid interim asset with realistic topology/materials and a complete facial rig.

Do not scrape or reuse unlicensed character assets. Record asset source, license, author, allowed redistribution, and source project file in the repository's asset manifest.

## Required asset contract

- Adult female appearance matching the approved visual reference.
- Full head, neck, shoulders and upper torso at minimum; full body and hands as a later extension.
- Skeletal rig for head, neck, eyes and upper body.
- Facial blendshapes or equivalent controls for blinks, brows, cheeks, smile/frown, jaw, lips, mouth shapes and visemes.
- Eye gaze and eyelid controls.
- Hair groom or high-quality hair cards with secondary motion.
- PBR skin material with realistic roughness, normal detail and subsurface scattering.
- Physically based eyes, teeth and mouth interior.
- Black AutoMindAI technical jacket with restrained blue accents and logo.
- Neutral pose and neutral expression as the default state.

## Versioned runtime IPC contract

Messages use JSON UTF-8 and include `protocol_version: 1`.

Qt to UE5:
- `set_expression`: expression name plus normalized emotion channels in [0,1].
- `set_visemes`: timestamped viseme weights for the current audio segment.
- `set_gaze`: normalized horizontal/vertical gaze target.
- `set_activity`: idle, listening, speaking, thinking, concerned, celebrating.
- `set_quality`: low, medium, high, cinematic.
- `set_identity`: selected avatar asset/profile ID; never arbitrary filesystem paths from untrusted input.

UE5 to Qt:
- `runtime_ready`, `runtime_failed`, `asset_loaded`, `asset_failed`.
- `performance_status`: frame time, GPU memory estimate, quality tier.
- `animation_status`: active expression/activity and whether viseme input is being received.

All messages must be validated, bounded in size, and fail closed. No IPC message may trigger ECU operations, file writes, or other privileged actions.

## Animation behavior

- Keep one stable identity and appearance across all emotional states.
- Blend emotions smoothly; do not switch between unrelated still images.
- Use actual speech phoneme/viseme timing for lip sync. Audio amplitude may be used only as a secondary jaw-motion signal.
- Add natural blinking, saccades, subtle breathing, head motion and upper-body gestures.
- Use the user's approved reference states: neutral, gentle smile, laugh, sadness/crying, reassuring smile, concern/empathy.
- Do not trigger crying or intimate/social gestures during technical work unless the dialogue context and user-approved behavior policy explicitly call for them.

## Delivery stages

1. **Asset qualification:** select or create a legally usable asset; validate topology, skeleton, facial rig, textures and reference likeness.
2. **UE5 standalone viewer:** load the asset in a minimal Windows application; verify camera, materials, animation and GPU stability.
3. **Facial control adapter:** map the existing 12 semantic channels to the asset's actual morph/control names; add missing visemes and cheek controls.
4. **IPC integration:** connect Qt to UE5 with versioned messages, timeouts, health checks and safe fallback.
5. **Audio-driven lip sync:** feed timestamped visemes from STT/TTS/audio pipeline and test against recorded speech.
6. **Performance and packaging:** test on supported Windows hardware, scale quality tiers, installer, crash recovery and logs.

## Acceptance gates

Do not mark the photorealistic avatar complete until:
- The actual rendered UE5 runtime visibly matches the approved visual reference at desktop size.
- Face, hair, eyes, skin and jacket are rendered from the licensed 3D asset, not a 2D portrait placed in a 3D scene.
- The same identity is preserved across all approved expressions.
- Facial expressions and speech visemes are demonstrated in a recorded runtime test.
- The runtime passes Windows startup/shutdown, GPU fallback, IPC timeout and crash-recovery tests.

## Current status (2026-12-08)

- Qt avatar controller and 12 semantic facial channels exist.
- A Blender procedural GLB and Balsam/Qt Quick 3D path exist as an integration prototype.
- The current model is visibly stylized and does not meet the approved visual reference.
- A camera/viewport adjustment was merged, but visual inspection confirms that model replacement is still required.
- UE5 runtime, licensed photorealistic asset, full facial rig and audio-driven viseme pipeline are not yet implemented.
