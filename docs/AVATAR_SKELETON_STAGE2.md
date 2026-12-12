# AutoMindAI — full-body articulated skeleton stage 2

Status: procedural limb rig and segment geometry added; CI validation required before acceptance.

## Delivered hierarchy

The stage-1 axial chain is retained. Stage 2 adds mirrored chains:

- Shoulder girdle → UpperArm → Forearm → Hand.
- Hand → Thumb (2 phalanges).
- Hand → Index, Middle, Ring and Pinky (3 phalanges each).
- Pelvis → Thigh → Shin → Foot → Toe.

## Geometry and skinning

Each arm, forearm, hand, finger phalanx, thigh, shin, foot and toe segment is generated as a separate rounded mesh segment and bound to its matching deform bone. Elbow, wrist, knee and ankle joint volumes are added as visual transitions. Existing face, neck, torso and facial morph bindings remain unchanged.

## Scope and limitations

This stage supplies a complete articulated bone hierarchy and first-pass segmented limb geometry. It is not a production anatomical muscle system. Finger collision, twist bones, IK, physically constrained joints, realistic joint deformation, cloth simulation and Unreal Engine 5.6 Win64 runtime validation remain future work.

## Validation gates

1. Confirm all required limb joints exist in the exported GLB skin.
2. Confirm every required joint is referenced by skinned geometry.
3. Validate parent chains, finite transforms and non-zero bone lengths.
4. Run Blender GLB generation, geometry checks and avatar regression tests.
5. Inspect neutral pose and limb articulation in Blender.
6. Import and test the asset in Unreal Engine 5.6 Win64 before production acceptance.
