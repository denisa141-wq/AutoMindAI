# Avatar eye anatomy, pupil response and gaze behaviour

## Required visible anatomy

Each eye must contain separate, correctly layered geometry:
- sclera (natural off-white, not pure white);
- iris with radial fibre detail, limbal ring and subtle colour variation;
- pupil with a true dark aperture appearance;
- transparent cornea with controlled reflections/highlights;
- upper and lower eyelids that follow the eyeball without clipping.

The iris and pupil must be separate from the sclera so they can move and change size independently. Both eyes must remain anatomically aligned and symmetric while allowing natural small asymmetries in gaze and blinking.

## Light-reactive pupil

Implement a pupil response controller driven by measured scene/lighting luminance:
- brighter environment -> pupil constricts smoothly;
- darker environment -> pupil dilates smoothly;
- use configurable minimum/maximum pupil diameter, response speed, smoothing and deadband;
- clamp all inputs and outputs; ignore invalid/non-finite luminance;
- avoid abrupt jumps and visible oscillation when lighting fluctuates;
- provide a neutral fallback when no reliable light estimate is available.

The response should be physically plausible and subtle. Do not infer real-world illumination from arbitrary screen pixels unless the user has explicitly enabled camera-based ambient-light estimation. Camera access is opt-in and must show a clear active indicator.

## Eye movement and gaze

Support independent, bounded eye rotations for left/right, up/down and convergence:
- track a selected gaze target (camera, user face, UI point or a world-space target supplied by the host);
- use smooth interpolation, acceleration limits and anatomically safe rotation limits;
- maintain binocular convergence for near targets and parallel gaze for distant targets;
- coordinate eye rotations with eyelid position and blink timing;
- include natural micro-saccades and occasional blink variation, but suppress idle gaze animation during precision tasks or when disabled;
- recover safely to camera/neutral gaze when a target is lost.

The Qt host remains authoritative for user permissions and gaze target selection. The UE5 companion only renders the approved gaze state; it must not activate a camera or perform background observation on its own.

## Runtime controls and protocol

Expose normalized, validated parameters for:
- ambient luminance estimate;
- pupil diameter target;
- left/right eye yaw and pitch;
- gaze target identifier or normalized target coordinates;
- blink amount and eyelid openness.

Keep light response, gaze tracking and expression emotion as separate animation channels so one cannot overwrite another. All values must be finite, clamped and rate-limited. Unsupported rig controls must be reported as capability gaps, not silently ignored.

### Companion gaze payload contract

The existing `avatar.state` event may include an optional `gaze` object alongside the required eight-channel `emotion` object. Omitting `gaze` preserves compatibility with older hosts. The current protocol layer simply accepts the absent field; the host/animation consumer must explicitly retain or restore neutral gaze.

Example:

```json
{
  "gaze": {
    "left_yaw_deg": -12.0,
    "left_pitch_deg": 4.0,
    "right_yaw_deg": -11.0,
    "right_pitch_deg": 4.5,
    "blink_left": 0.1,
    "blink_right": 0.0,
    "ambient_luminance": 0.65
  }
}
```

All six eye rotation/blink fields are required when `gaze` is present. Yaw is limited to -25..25 degrees, pitch to -15..15 degrees, and blink to 0..1. `ambient_luminance` is optional and, when supplied, must be 0..1. The host must provide an explicitly permitted luminance estimate; the Unreal companion never activates a camera or infers ambient light from screen pixels. Invalid gaze data rejects the complete `avatar.state` message rather than partially applying it.

## Validation / acceptance

Create close-up preview and automated checks for:
1. visible sclera, iris, pupil and corneal highlight on both eyes;
2. pupil diameter visibly decreases under bright test lighting and increases under dim test lighting;
3. pupil changes are smooth and remain within configured bounds;
4. eyes follow targets left, right, up, down and near/far without clipping;
5. convergence is plausible and both eyes remain aligned;
6. eyelids follow gaze and blinking without exposing gaps or intersecting the eyeball;
7. invalid lighting/target inputs fall back safely;
8. the exported GLB contains the required eye meshes/materials and all mapped controls.

## Quality target

The current procedural eye geometry is only a first-pass proxy. The final maximum-quality avatar requires detailed iris shaders/textures, corneal refraction/reflection, physically plausible pupil aperture control and a rig-specific gaze mapping validated in the actual UE5 character.
