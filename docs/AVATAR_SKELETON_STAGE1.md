# Avatar skeleton — native MHR-126 contract

## Current decision

The procedural head-and-shoulders skeleton described by earlier stages is retired and is no longer an accepted runtime rig. The only permitted full-body skeleton is the official Meta MHR v1.0.1 LOD0 rig with exactly 126 joints.

## Canonical requirements

- Preserve all 126 native MHR joint identifiers.
- Preserve the source hierarchy, bind pose and skin weights.
- Use `assets/mhr_126_bone_catalog_ru.json` for display labels only.
- Keep expression channels in the MHR expression runtime adapter; do not rename native bones to match an older semantic rig.
- Validate the exported GLB against the exact 126-joint catalog.

## Validation

1. Verify the official FBX asset checksums.
2. Import all seven MHR LODs in Blender.
3. Validate one root, complete parent chains, finite transforms and non-zero bone lengths.
4. Verify source/export hierarchy and skin-weight statistics.
5. Import into UE5.6 Win64 and test animation, IK, facial controls and deformation.

Blender contract checks do not replace UE5.6 runtime validation. Do not mark the skeleton production-ready until all runtime gates pass.
