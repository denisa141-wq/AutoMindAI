# Provisional user STL attachment to MHR-126

This workflow implements the owner's explicit decision to make a provisional attachment now and refine anatomical fit during a later avatar-improvement pass.

## Behavior

- Imports the pinned user files `SKULL_CRANIAL_MAXILLA.stl` and `SKULL_MANDIBLE.stl`.
- Requires exact SHA-256 matches before touching the scene.
- Requires exactly one native MHR armature with 126 joints, including `c_head` and `c_jaw`.
- Requires native hierarchy `c_jaw` parented to `c_head`.
- Bone-parents the cranium to `c_head` and mandible to `c_jaw`, preserving each imported world matrix.
- Keeps the two meshes and mesh datablocks separate.
- Verifies MHR rest-bone matrices, existing body geometry, vertex groups and weights are unchanged.
- Saves to a new .blend path and emits a JSON report.

## Deliberate limits

This is a provisional hierarchy attachment, not a validated anatomical joint. It does not infer a hinge axis, create a physics/constraint joint, calibrate the TMJ, align occlusion, or test mouth opening. It applies no guessed scale/offset/rotation and does not weld meshes or transfer skin weights. The STL coordinate convention is preserved as imported; no `0.001` factor is applied.

The owner's prior working convention records source scales of 0.089 (cranium) and 0.061 (mandible), metre-space distances, and Y-up. The binary STL itself does not encode those units or transforms. The script therefore preserves the actual imported world matrices rather than silently applying another scale conversion. Any source-object scale already represented in the supplied scene/import pipeline must be verified in the generated report before anatomical calibration.

## Run

```bash
blender --background existing_mhr_scene.blend --python tools/attach_user_skull_stl_mhr126.py -- \
  --cranium-stl SKULL_CRANIAL_MAXILLA.stl \
  --mandible-stl SKULL_MANDIBLE.stl \
  --output-blend output/user_skull_mhr126_provisional.blend \
  --report output/user_skull_mhr126_provisional.json
```

Unreal Engine 5.6 Editor/runtime is `SKIPPED_BY_USER`, not passed.
