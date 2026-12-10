# Avatar Runtime Morph Contract

Status: schema and capability contract; raw GLB morph playback is not yet wired to Qt Quick 3D.

## Single source of truth

The normalized facial state is owned by `automind::avatar::AvatarController` in
`src/avatar/avatar_controller.hpp`. The Qt presentation bridge exposes the same
state as QML properties. Asset adapters must consume these normalized values and
must not invent a second emotion or speech state.

## Channel names

| Normalized channel | QML property | Meaning |
| --- | --- | --- |
| eye_blink_left / eye_blink_right | eyeBlinkLeft / eyeBlinkRight | Independent eyelid closure |
| brow_down_left / brow_down_right | browDownLeft / browDownRight | Brow lowering |
| brow_inner_up_left / brow_inner_up_right | browInnerUpLeft / browInnerUpRight | Inner brow raise |
| mouth_smile_left / mouth_smile_right | mouthSmileLeft / mouthSmileRight | Smile |
| mouth_frown_left / mouth_frown_right | mouthFrownLeft / mouthFrownRight | Frown |
| jaw_open | jawOpen | Jaw opening |
| mouth_pucker | mouthPucker | Lip rounding |
| tongue_out / tongue_up / tongue_down / tongue_curl | tongueOut / tongueUp / tongueDown / tongueCurl | Tongue pose |

All weights are normalized to [0, 1]. Emotion and speech calculations remain in
AvatarController; render adapters only translate channels to asset-specific controls.

## Current adapter capabilities

- Procedural QML fallback: consumes jaw, lip, eye and tongue properties directly.
- QML rig loaded by Loader3D: receives explicit `Binding` values for the supported
  face, tongue, pupil and gaze properties.
- Raw GLB loaded by RuntimeLoader: currently display-only. A Qt-independent
  `GlbMorphAdapter` now validates the 16 imported target names and maps normalized
  weights by stable name, but no RuntimeLoader importer currently supplies the names
  or applies the mapped weights to the scene. The UI therefore reports
  `facialControlsAvailable == false` for this path and explicitly states that
  facial/tongue control is not connected.

Do not mark a GLB as facially controllable merely because RuntimeLoader reports
Success. The importer integration must pass the actual imported names to `GlbMorphAdapter`,
check its bind report, then apply the returned name-to-weight map to the matching
runtime models. It must preserve the current display-only status until the complete
path is verified and expose a visible error for missing, duplicate or invalid names.

## Required validation before enabling GLB controls

1. Load a representative exported GLB in the supported Qt Quick 3D version.
2. Enumerate/import its morph targets and pass their names to `GlbMorphAdapter`.
3. Resolve the adapter's output names to actual runtime model targets without relying on array order.
4. Apply each channel independently and verify the resulting deformation.
5. Verify simultaneous jaw, lip, tongue and emotion weights do not overwrite each other.
6. Reject missing or duplicate target names with a visible diagnostic.
7. Run a Qt runtime test and a visual review on the actual avatar asset.

This contract deliberately distinguishes asset loading from functional facial animation.
