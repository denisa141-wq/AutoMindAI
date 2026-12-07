# AutoMindAI Virtual Assistant Avatar

## Design reference

The user-provided portrait is the visual reference for the first assistant avatar: a feminine, photorealistic character with long silver-white hair, blue eyes, a calm neutral expression, and a light silver-blue outfit. Preserve the recognizable facial design and overall visual identity when producing the 3D asset.

## Product role

The avatar is the visual embodiment of the AutoMindAI assistant. It must support the same assistant identity across the Android and Windows clients, while remaining an optional presentation layer: diagnostics and core assistant functions must continue to work when 3D rendering is unavailable or disabled.

## Planned capabilities

- 3D character asset support, preferably glTF 2.0 / GLB.
- Facial expressions and eye/head movement.
- Viseme-based lip synchronization driven by speech audio.
- Voice input and output integration with the existing conversation layer.
- Contextual presentation of diagnostic findings, DTC explanations, live-data observations and repair steps beside the avatar.
- User settings to enable/disable the avatar and select a reduced-performance mode.
- Graceful fallback to a static portrait or standard chat UI on unsupported devices.

## Architecture constraints

- Keep avatar rendering separate from the diagnostic core and AI conversation orchestration.
- Define a platform-neutral avatar state/events interface; implement rendering adapters per client platform.
- Do not couple the avatar to a specific AI provider or speech vendor.
- Do not claim visual perception: the avatar can only describe vehicle data and images actually supplied to supported input pipelines.
- Do not allow avatar speech or AI suggestions to initiate ECU writes, coding, adaptations or other safety-critical vehicle actions.
- Keep voice, animation and 3D assets optional so the application remains usable on low-resource devices.

## Asset status

The supplied image is a 2D design reference, not a rigged 3D model. A production avatar still requires a licensed or original rigged GLB/glTF asset with facial blendshapes/visemes, suitable textures, skeleton and animation clips. The reference image should be added to the repository's asset directory when its binary is available in the repository upload workflow.

## Implementation status

- Implemented: platform-neutral C++ avatar presentation controller in `src/avatar/`.
- Implemented: render-mode selection state, activity states, asset URI storage, bounded speech-level input and lip-sync gating rules.
- Implemented: unit tests for default state, asset requirements, speech gating, invalid levels and disabled-avatar behavior.
- Implemented: optional Qt Quick 3D preview scene in `qml/Avatar3D.qml`, loaded dynamically by the desktop dashboard when the Qt Quick 3D module is available; the existing 2D preview remains the fallback.
- Not implemented: production rigged character, Android renderer, audio capture/playback, speech synthesis or phoneme/viseme extraction. The current 3D preview is a procedural geometric placeholder, not the final portrait-derived character. The speech-level interface is only a controlled input for a future audio pipeline; it does not generate lip-sync data by itself.

The Qt desktop CI workflow installs Qt Quick 3D and builds the optional preview when that module is available. The current CI/build result must be checked before treating the new code as verified. The avatar remains a presentation-only module and cannot invoke vehicle-control or ECU-programming operations.
