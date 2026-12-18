# User-provided skull and mandible reference meshes

This folder is reserved for the selected user-provided STL pair after source calibration.

## Selected source

- Cranium/maxilla: `SKULL_CRANIAL_MAXILLA.stl`
- Mandible: `SKULL_MANDIBLE.stl`
- Source hashes and measured bounds are recorded in `assets/user_skull_stl_source.v1.json`.
- Units and coordinate axes are currently unknown; do not import with an assumed unit scale.

## Import boundary

1. Keep both meshes as separate static reference meshes.
2. Do not assign a skeletal mesh or skeleton during import.
3. Do not create jaw bindings, Control Rig constraints, skinning, retargeting or weight transfer until calibration is reviewed.
4. Keep reference meshes hidden/not placed by default until scale and neutral alignment are validated.
5. Preserve the canonical MHR skeleton exactly as 126 joints, including hierarchy, bind pose, weights and existing facial runtime.

The prior Open Anatomy assets are not the selected skull source for this integration. Do not use their transforms or measurement findings to position the user STL pair.

## Runtime validation

Unreal Engine 5.6 Editor/runtime is `SKIPPED_BY_USER`; this is not a pass. Blender scene calibration and visual review remain pending.
