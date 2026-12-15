# MetaHuman face curve driver

The Unreal companion has two facial output paths. The generic `UAvatarFaceAnimationComponent` writes ARKit-style morph targets and is intended for the generated GLB/test rig. For a MetaHuman, use `UFaceCurveDriverComponent` only and leave `bApplyAsMorphTargets` disabled. This avoids trying to write MetaHuman Control Rig channels as mesh morph targets.

## MHR expression runtime integration

`UMhrExpressionRuntimeComponent` is the runtime bridge for the reviewed 72-value Meta MHR expression vector. It does not replace either facial system and does not write to a mesh or animation graph directly.

### Select one output path

- **Generated GLB / generic morph rig:** set `OutputMode = AvatarMorphTargets`. Assign (or allow auto-discovery of) `UAvatarFaceAnimationComponent`. The bridge forwards the 14 reviewed canonical morph channels through `SetExternalMorphWeights()`; the existing component remains the only morph writer and continues to own gaze, blinking, emotion and speech.
- **MetaHuman:** set `OutputMode = MetaHumanFaceCurves`. Assign (or allow auto-discovery of) `UFaceCurveDriverComponent`. Configure `MetaHumanCurveNames` from canonical MHR morph names to the exact curve names exposed by the selected Face Animation Blueprint. The bridge forwards only configured targets through `SetExternalFaceCurves()`; the driver composes them with emotion and speech and smooths the external layer independently.

The bridge is the Unreal-side consumer API: it does not run the MHR reconstruction model, import an FBX, or generate coefficient frames itself. The upstream MHR inference/import pipeline must supply each 72-value frame to `SubmitExpressionCoefficients()` on the game thread.

Call `SubmitExpressionCoefficients(Coefficients)` with exactly 72 values on the game thread. Values are finite-checked and clamped to [0,1]. Bilateral MHR pucker values at indices 40 and 41 are averaged into the single `mouthPucker` channel. The four tongue channels remain intentionally unmapped because the current reviewed MHR expression set does not establish reliable tongue deformation targets. An input vector with any other length is rejected and leaves the previous pose unchanged.

Call `ClearExpression()` when the MHR source stops or changes avatar. The MetaHuman curve layer releases smoothly; the generic morph layer returns through the existing morph smoothing. Do not attach both facial output components as active writers to the same face mesh. The bridge selects one destination; it does not disable a separately ticking component.

`GetValidationWarnings()` reports missing target components, a missing GLB face mesh, an enabled morph-target writer in MetaHuman mode, and incomplete MetaHuman curve-name configuration. For MHR-specific curve checks, call `GetMetaHumanCurveInventoryWarnings(AvailableCurveNames)` with the exact selected rig inventory. The existing `UFaceCurveDriverComponent::GetCurveInventoryWarnings()` continues to validate its emotion and speech mappings.

## Blueprint setup

1. Open the MetaHuman character Blueprint and add `UFaceCurveDriverComponent`.
2. In the component, leave `bApplyAsMorphTargets = false`.
3. Keep the eight emotion mappings or replace every curve name with the actual face-control curve names exported by the selected MetaHuman Face Animation Blueprint. The bundled names are suggestions, not a verified mapping for every MetaHuman version.
4. In the MetaHuman Face Animation Blueprint, obtain the component with `Get Component by Class (FaceCurveDriverComponent)` from the owning actor. Read `GetFaceCurves()` on the game thread and pass the resulting curve values to the face animation graph's `Modify Curve` stage. Do not query actor components from worker-thread animation update code.
5. Map all 17 configurable speech curve names in `SpeechCurves`: six mouth curves, four base tongue curves and seven Russian articulation curves (tip/front/mid/back raise, groove, lateral and trill). The seven RU_* articulation classes are driven by aligned Russian phoneme data. Curves are optional if the selected MetaHuman rig does not expose them; leave unavailable names unset rather than mapping them to unrelated controls.
6. Confirm the face graph does not overwrite these controls later in the same animation graph. If it does, place the curve modification after the facial Control Rig node or merge the values in that graph.

## Configuration diagnostics

The component exposes `GetConfigurationWarnings()` for a Blueprint-side preflight. It reports unsupported emotion channel names, empty curve names, duplicate emotion channel/curve pairs, non-finite or out-of-range weights, speech targets that collide on one curve, and a missing face mesh when morph-target output is enabled. Optional speech curves may be left unset.

These checks validate the component configuration only. They cannot prove that a curve exists in a particular MetaHuman Face Animation Blueprint or that a later graph node does not overwrite it. The selected asset and Animation Blueprint still require the validation checklist below.

### Validate against the selected rig

Call `GetCurveInventoryWarnings(AvailableCurveNames)` from Blueprint after supplying the curve-name inventory for the exact face rig used by the Animation Blueprint. The function checks every configured emotion and non-empty speech target name against that inventory and reports missing names once. An empty inventory is reported as an unvalidated rig, not treated as success. This API deliberately accepts the inventory as input: it does not guess MetaHuman control names or claim to discover curves from a different asset. The caller must obtain the names from the selected rig/Animation Blueprint (for example, from a project-maintained asset validation utility). It still cannot detect later graph nodes that overwrite a curve; verify graph order in the checklist.

## Body pose and gesture intent

The component exposes GetBodyPoseParameters(), a Blueprint-readable structure with normalized head pitch/yaw/roll, torso lean, shoulder lift, gesture openness/emphasis and attention signals. Emotion-derived values are combined with optional authenticated `avatar.gaze` relative intent events (normalized yaw/pitch, confidence and a 100–5000 ms TTL). Gaze intent smoothly expires back to the emotion-derived baseline. These are intent parameters, not bone rotations: the selected MetaHuman Animation Blueprint must map them to additive pose assets, Control Rig controls or layered blend weights, with rig-specific limits and locomotion blending. The independent eye controls from `GetGazeParameters()` remain available for eye rotation and blinking.

## Runtime behavior

`UFaceCurveDriverComponent` consumes the authenticated companion's `avatar.state` emotion/eye-gaze payload, optional `avatar.gaze` relative head-attention intent events, and `speech.started`, `speech.visemes` and `speech.ended` events. Emotion channels are smoothed, and speech-derived curve values have their own smoothing stage before both are combined into one curve map. Viseme batches are turn-scoped, ordered, limited to 64 events per packet and 512 queued events per turn. The host sends a future UTC playback-start timestamp in `speech.started`, queues the viseme batches, and starts the audio at that same scheduled instant; Unreal maps the timestamp onto its world-time clock so WebSocket delivery latency does not become a fixed lip-sync delay. Older clients without the timestamp fall back to event-receive time. Stale turn IDs, invalid numbers, unsupported visemes and malformed batch metadata are rejected.

The curve map is exposed with `GetFaceCurves()`. The MetaHuman Face Animation Blueprint remains the final adapter to the exact rig curves. There is no claim of a completed live MetaHuman test until the plugin is built in UE 5.6 and the project is run with an actual licensed MetaHuman asset.

## Body animation setup

1. In the Animation Blueprint, get the owning actor's UFaceCurveDriverComponent on the game thread.
2. Read GetBodyPoseParameters() and cache the values for the animation update.
3. Map normalized signals to additive head/torso pose assets or Control Rig controls. Start with conservative ranges and preserve the locomotion pose.
4. Use GestureOpenness, GestureEmphasis and Attention as blend weights for authored gesture clips; do not convert them directly to world-space movement.
5. Validate transitions between all eight emotions and neutral before enabling expressive gestures by default.

## Validation checklist

- UE 5.6 Win64 Development and Editor targets compile.
- The Face Animation Blueprint receives all eight emotion curves.
- A known `aa` viseme increases jaw-open and lowers the tongue; `PP` closes the lips; `ou` increases pucker.
- Aligned Russian /t d n/ drives dental tip raise; palatalized consonants and /j/ raise the tongue front/body; /s z ts/ form a groove; /ʂ ʐ tɕ ɕ/ use the postalveolar shape; /k g x/ raise the tongue back; /r/ drives the trill intent; /l/ drives lateral shaping.
- `speech.ended` returns the speech-driven curves to neutral without clearing persistent emotion state.
- Emotion and speech can overlap without one overwriting the other.
- EndPlay removes avatar-state, eye-gaze, head-gaze and speech-event delegates.
- Relative head-gaze targets expire within their declared TTL and return smoothly to the emotion-derived baseline.
- The generated GLB path remains functional and does not require MetaHuman.
- Exactly one facial output path is active per avatar: `AvatarFaceAnimationComponent` for the GLB/test rig OR `FaceCurveDriverComponent` for MetaHuman. Do not attach both as writers to the same face mesh.

## Gaze protocol consumption

The desktop host publishes `avatar.state` immediately after companion authentication and whenever its presentation state changes. The eye controller refreshes at approximately 30 Hz; each payload contains all eight emotion channels and a validated gaze object with bilateral automatic blink values. The component consumes the optional `payload.gaze` object from `avatar.state`. It validates all six required eye values again at the Unreal boundary (yaw -25..25 degrees, pitch -15..15 degrees, blink 0..1) and accepts optional `ambient_luminance` in 0..1. A missing gaze object targets neutral eye rotations and open eyelids for backwards compatibility. Malformed gaze rejects the complete avatar-state update.

The Blueprint-pure `GetGazeParameters()` function exposes smoothed left/right yaw and pitch, blink amounts, and the optional luminance estimate. Values are interpolated with bounded frame delta and clamped each tick. The Animation Blueprint must map these values to the selected MetaHuman eye and eyelid controls; no rig-specific curve names or direct bone rotations are assumed by the C++ component. Ambient luminance is data only: pupil-size response still requires a separately authored, validated rig mapping. Camera access is not performed by this component.

### Gaze Animation Blueprint wiring

1. On the game thread, obtain `UFaceCurveDriverComponent` from the owning MetaHuman actor and read `GetGazeParameters()`.
2. Cache the struct for the animation update; do not query actor components from worker-thread update code.
3. Map left/right yaw and pitch to the actual eye-control channels for the installed MetaHuman rig, respecting the component's anatomical limits.
4. Map blink values to eyelid controls, where 0 means open and 1 means fully closed.
5. If `bHasAmbientLuminance` is true, optionally map luminance to a separately smoothed pupil-diameter control. Do not treat luminance as a pupil diameter.
6. Validate neutral fallback, independent eye movement, convergence and blinking in a close-up preview. Exact rig mapping remains asset/version-specific.
