# Full-body skeleton — MHR-126 validation gates

The previous procedural limb hierarchy and segmented proxy rig have been retired. They are not a supported fallback and are not part of the current runtime asset pipeline.

The full-body target is the official Meta MHR v1.0.1 LOD0 skeleton with 126 native joints. The MHR source hierarchy, bind pose, mesh and skin weights remain canonical.

## Required validation

1. Confirm all 126 canonical joints exist in the exported GLB skin.
2. Confirm every expected MHR joint is referenced correctly by the skin.
3. Validate parent chains, finite transforms and non-zero bone lengths.
4. Inspect all seven LODs and compare exported hierarchy and weight statistics with the source.
5. Inspect neutral pose and joint articulation in Blender.
6. Keep the validated GLB export and its structural reports as the production acceptance evidence; Unreal Editor import is optional and is not a project gate.

## Not yet claimed

A complete bone hierarchy does not prove realistic joint deformation. Skin deformation, twist behavior, IK, Physics Asset, animation retargeting and all LOD transitions remain separate validation gates.
