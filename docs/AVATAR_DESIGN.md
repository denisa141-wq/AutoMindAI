# AutoMindAI Virtual Assistant Avatar

## Design reference

The approved AutoMindAI identity is an adult feminine digital human with warm natural skin, long voluminous wavy chestnut-brown hair (#4B2E25), brown eyes (#6A432B), natural chestnut eyebrows (#5A3828), and a calm attentive expression. Clothing is a fitted matte-black technical jacket with restrained electric-blue accents and a visible AutoMindAI chest logo. Keep the same identity across the Qt preview, GLB and MetaHuman renderers.

## Product role

The avatar is the visual embodiment of the AutoMindAI assistant. It must support the same assistant identity across the Android and Windows clients, while remaining an optional presentation layer: diagnostics and core assistant functions must continue to work when 3D rendering is unavailable or disabled.

## Planned capabilities

- 3D character asset support, preferably glTF 2.0 / GLB.
- Emotion presets: neutral, smile, frown, sad, happy and crying.
- Eye, eyebrow and mouth pose changes driven by the selected emotion.
- Wind strength control for secondary hair movement on compatible rigs.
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

The supplied image is the design reference. A portrait derived from it is included as `assets/assistant_portrait.jpg` and packaged into the Qt QML resources. The current app displays this static 2D portrait in the female avatar selector and dashboard. It is not a rigged 3D model.

## Implementation status

- Implemented: platform-neutral C++ avatar presentation controller in `src/avatar/`.
- Implemented: render-mode selection state, activity states, asset URI storage, bounded speech-level input and lip-sync gating rules.
- Implemented: unit tests for default state, asset requirements, speech gating, invalid levels and disabled-avatar behavior.
- Implemented: Qt/QML presentation bridge exposing avatar activity and voice-enabled state to the desktop UI.
- Implemented: chat request activity is represented as `Thinking`; it is not reported as speech.
- Implemented: Qt regression coverage for activity transitions, voice-gated lip-sync state, emotion selection and wind-strength validation.
- Implemented: automatic response-tone mapping for assistant replies. Strong positive wording selects happy, gratitude selects smile, empathetic/apology wording selects sad, warnings select frown, and ordinary technical replies return to neutral. Crying remains a manual-only expression to avoid inappropriate tear animation from text classification.
- Implemented: procedural preview facial poses for neutral, smile, frown, sad, happy and crying states, including eye narrowing, eyebrow angles and visible tears.
- Implemented: a dashboard emotion selector and wind-strength slider; the procedural preview uses these to animate its hair-lock geometry.
- Implemented: static photo-derived portrait asset in `assets/assistant_portrait.jpg`, displayed in the female avatar selector and dashboard.
- Retained: optional Qt Quick 3D geometric preview scene in `qml/Avatar3D.qml` for future work; it is not the photo-derived character.
- Not implemented: production rigged character, Android renderer, audio capture/playback, speech synthesis or phoneme/viseme extraction. The procedural expressions and wind-swaying hair currently apply only to the built-in geometric preview. An imported GLB is rendered by RuntimeLoader but its blendshapes, eye bones, hair bones and physics are not yet driven by this state bridge. The current image is a static portrait, not a rigged or animated character. The optional 3D preview remains a procedural geometric placeholder. The speech-level interface is only a controlled input for a future audio pipeline; it does not generate lip-sync data by itself.

The Qt desktop CI workflow installs Qt Quick 3D and builds the optional preview when that module is available. The presentation bridge is now connected to the Qt desktop UI; the chat controller drives only the `Thinking` state. The speech-level input is an adapter point for a future real audio playback source and is not populated by synthetic values. The current CI/build result must be checked before treating the new code as verified. The avatar remains a presentation-only module and cannot invoke vehicle-control or ECU-programming operations.


## Photo-derived motion preview

- Added `assets/assistant_portrait_speaking.jpg`, a four-frame horizontal sprite strip derived from the supplied portrait.
- The dashboard uses Qt Quick `AnimatedSprite` while `chatController.busy` is true and returns to the static portrait while idle.
- This is a lightweight visual reaction preview, not audio-driven lip synchronization, phoneme alignment, or a rigged 3D character. The animation should be replaced or driven by the speech pipeline when voice output is implemented.


## Runtime 3D asset loading

- The optional Qt Quick 3D preview can load glTF 2.0 assets in `.gltf` or binary `.glb` form through Qt Quick 3D AssetUtils `RuntimeLoader`.
- The model URL, scale and vertical offset are exposed as properties on `Avatar3D.qml`; the current profile UI does not yet select or persist a model path.
- The procedural preview remains visible when no model is configured or while the runtime loader has not completed successfully.
- The runtime loader must only be given trusted local application assets. Qt documents that it does not sandbox or validate asset contents.
- A production character still requires a supplied, tested GLB with a suitable rig and facial morph targets or a compatible skeleton. The built-in geometric preview now demonstrates emotion poses and wind-driven hair-lock movement. These controls do not yet animate morph targets or bones inside imported GLB files; that requires a model with documented morph-target and bone names plus a rig-specific adapter.


## Rigged GLB contract and validation

- Added `assets/avatar_rig_manifest.json` as the canonical naming contract for the first production character.
- Added `docs/AVATAR_RIGGING_GUIDE.md` with the exact Blender bone/shape-key names and glTF export checklist.
- The contract requires facial morph targets for bilateral blinking, brow movement, smiling, frowning, jaw opening and lip pursing.
- The contract requires named head, neck, eye and secondary hair joints that are actually referenced by a glTF skin.
- Added `tools/validate_avatar_glb.py` to inspect both binary GLB and JSON glTF files, validate the glTF 2.0 header/document, check target-name counts against primitive morph targets, and verify that required joints are used by a skin.
- Added Python regression tests and registered them with CTest when a Python 3 interpreter is available.
- Validation is structural only: it does not render the model or prove that deformations look correct.
- The current Qt 6.8 RuntimeLoader path does not expose the newer runtime node-query API documented for Qt 6.12. The rig manifest therefore establishes a stable asset contract first; runtime discovery/control of imported GLB nodes remains a separate adapter task and must not be claimed as implemented yet.
- No production rigged GLB has been supplied or added. The original portrait remains a visual reference, not a 3D asset.

## Avatar model profile setting

- The assistant profile stores an optional local model URL in `assistant.avatar_model_url`.
- The profile UI provides a Qt Quick Dialogs file picker filtered to `.glb` and `.gltf` files; manual URL entry is not required.
- Profile validation accepts only local `file://` URLs with supported extensions and verifies that the selected file exists, is a regular file, and is readable.
- Clearing the model selection keeps the procedural preview as the fallback.
- Regression tests cover URL persistence, missing-file rejection, unsupported extensions, and clearing the optional model setting.
- The selected document is copied immediately into the application's private `AppDataLocation` directory. This is intended to support Android `content://` document-provider URLs without depending on a temporary picker permission after the app restarts.
- Import accepts `.glb` and `.gltf`, rejects empty files, and enforces a 512 MiB copy limit. The saved profile points to the app-private local copy, which can be reopened by the 3D loader.
- Qt documents Android content-URI access through its Android file engine and the native document picker; actual behavior still requires a device test on supported Android versions.
- RuntimeLoader does not sandbox or validate asset contents. Only trusted local model files should be selected.
- No automated end-to-end 3D rendering test or production rigged character is included.


## Recent integration correction

- The dashboard now activates the Qt Quick 3D preview for both `realistic-3d` and `stylized-3d` profile styles, including when no external GLB has been selected; the built-in geometric preview is therefore available for the default 3D style.
- The procedural preview now receives the avatar bridge's bounded `lipSyncLevel` and changes mouth opening from that value. This is only an animation input hook: no microphone capture, speech synthesis, audio playback, phoneme extraction or automatic speech-level feed is implemented yet.

## Optional 20-frame portrait animation

- The dashboard can use `assets/assistant_portrait_speaking_20.png` as a 20-frame, 5-column by 4-row sprite sheet.
- Each frame is 264 × 320 pixels; the full sheet is 1320 × 1280 pixels.
- When the asset exists at CMake configure time, it is added to the Qt QML resources and the dashboard uses 20 frames at 10 FPS.
- If the asset is absent, CMake omits it and the dashboard safely retains the existing four-frame sprite.
- The 20-frame image is a visual speech animation only. It is not synchronized to phonemes or actual TTS audio.
