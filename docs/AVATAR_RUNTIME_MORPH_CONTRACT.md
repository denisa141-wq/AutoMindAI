# Avatar Runtime Morph Contract

Status: schema and capability contract; raw GLB morph playback is not yet wired to Qt Quick 3D.

## Single source of truth

The normalized facial state is owned by `automind::avatar::AvatarController` in
`src/avatar/avatar_controller.hpp`. The Qt presentation bridge exposes the same
state as QML properties. Asset adapters must consume these normalized values and
must not invent a second emotion or speech state.

The visual identity source of truth is `assets/avatar_identity_profile.json`.
The canonical profile remains `automindai_female_primary_v1`: an adult female
digital human with natural silver hair and grey-blue eyes, wearing the black
AutoMindAI technical uniform with restrained electric-blue accents. All renderers,
previews and future avatar exports must use this profile. Do not silently substitute
the later chestnut-hair/brown-eye concept.

## Identity implementation requirements

- Silver hair: `#C2C7CF`, with cool graphite-silver roots `#777E89`; preserve
  strand-level variation and natural shading. Avoid flat white or chrome-like
  reflections.
- Grey-blue irises: `#8FAFC4`; verify the color under neutral white lighting.
- Eyebrows: cool ash/taupe `#777985`, softly arched and naturally textured.
- Preserve the existing face proportions, realistic skin detail, black technical
  uniform, restrained blue accents and visible AutoMindAI chest logo.
- MetaHuman and custom renderers must share the same identity profile ID and be
  visually compared from front and three-quarter views before production approval.

## Channel names

The canonical production contract contains 18 required channels. The manifest,
platform-neutral controller, GLB adapter and Qt presentation bridge must expose
the same names. Additional morph targets in imported assets are permitted as
optional asset data; they are not runtime-controlled unless explicitly added to
this contract.

| Normalized channel | QML property | Meaning |
| --- | --- | --- |
| eye_blink_left / eye_blink_right | eyeBlinkLeft / eyeBlinkRight | Independent eyelid closure |
| brow_down_left / brow_down_right | browDownLeft / browDownRight | Brow lowering |
| brow_inner_up_left / brow_inner_up_right | browInnerUpLeft / browInnerUpRight | Inner brow raise |
| mouth_smile_left / mouth_smile_right | mouthSmileLeft / mouthSmileRight | Smile |
| mouth_frown_left / mouth_frown_right | mouthFrownLeft / mouthFrownRight | Frown |
| jaw_open | jawOpen | Jaw opening |
| mouth_pucker | mouthPucker | Lip rounding |
| cheek_puff_left / cheek_puff_right | cheekPuffLeft / cheekPuffRight | Independent cheek inflation |
| tongue_out / tongue_up / tongue_down / tongue_curl | tongueOut / tongueUp / tongueDown / tongueCurl | Tongue pose |

All normalized runtime weights are finite and clamped to [0, 1]. The GLB adapter
requires all 18 canonical names, binds by exact name rather than array position,
and rejects missing, empty or duplicate names. Extra imported names are tolerated
as optional asset channels and are not emitted by the AutoMindAI adapter. Emotion
and speech calculations remain in AvatarController; render adapters only translate
channels to asset-specific controls. The Meta MHR source adapter retains its separate
signed [-1, 1] coefficient domain; conversion into this normalized runtime contract
must be explicit at the integration boundary.

## Current adapter capabilities

- Procedural QML fallback: consumes jaw, lip, eye and tongue properties directly.
- QML rig loaded by Loader3D: receives explicit `Binding` values for the supported
  face, tongue, pupil and gaze properties.
- Raw GLB loaded by RuntimeLoader: currently display-only. Qt's runtime-loaded scene
  is not yet connected to a named morph-target adapter. The UI therefore reports
  `facialControlsAvailable == false` for this path and explicitly states that
  facial/tongue control is not connected.

Do not mark a GLB as facially controllable merely because RuntimeLoader reports
Success. A future GLB adapter must resolve stable morph names (not array order),
validate that every required channel exists, clamp weights, and expose an explicit
ready/error state before `facialControlsAvailable` can become true.

## Required validation before enabling GLB controls

1. Load a representative exported GLB in the supported Qt Quick 3D version.
2. Enumerate/import its morph targets and verify stable name-to-target resolution.
3. Apply each channel independently and verify the resulting deformation.
4. Verify simultaneous jaw, lip, tongue and emotion weights do not overwrite each other.
5. Reject missing or duplicate target names with a visible diagnostic.
6. Run a Qt runtime test and a visual review on the actual avatar asset.
7. Verify silver hair and grey-blue eyes against the canonical profile under neutral
   lighting in both renderer implementations.

This contract deliberately distinguishes asset loading from functional facial animation.
