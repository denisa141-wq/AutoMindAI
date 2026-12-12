# AutoMindAI — articulated skeleton stage 1

Status: source implementation added; Blender generation and deformation tests are pending CI.

## Delivered rig

The procedural integration asset now has a connected axial chain:

`Root -> Pelvis -> Spine_01 -> Spine_02 -> Spine_03 -> Neck_01 -> Neck_02 -> Head`

The upper spine also parents mirrored `Clavicle.L/R` and `UpperArm.L/R` pivots. Head children retain jaw, eye and hair controls. Existing facial morph targets remain the fine-expression layer.

## Skinning

- Torso vertices blend across pelvis and three spine groups by vertical position.
- Upper outer shoulder vertices receive a bounded clavicle influence.
- Neck mesh is bound to Neck_01; collar is bound to Spine_03.
- Face, eyes, jaw and hair retain their existing specialized bindings.
- Bone names are semantic internal names; an Unreal/MetaHuman adapter must map them to the imported asset skeleton without destructive renaming.

## Scope and limitations

This is stage 1 for the existing head-and-shoulders integration mesh. It does not claim a complete full-body production rig: forearms, hands, fingers, legs, feet, twist bones and physics constraints are not included. The upper-arm pivots currently provide hierarchy and attachment points; the prototype jacket/torso mesh does not include separate arm geometry.

## Required validation

1. Run the skeleton source-contract test.
2. Generate the GLB with Blender 4.x.
3. Validate one root, connected required parent graph, finite transforms and non-zero bone lengths.
4. Inspect neutral pose and spine/neck/head/clavicle rotations in Blender.
5. Import into Unreal Engine 5.6 Win64 and test retargeting/animation.
6. Verify torso deformation and shoulder transitions on the actual mesh.

Do not mark the rig production-ready until Blender deformation review and UE5.6 Win64 runtime validation pass.
