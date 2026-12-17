# Skull-to-MHR integration contract

Status: specification and validation gate only. No production attachment is claimed.

## Goal
Integrate the Open Anatomy skull reference with the canonical full-body Meta MHR-126 skeleton as one articulated anatomical hierarchy while preserving the original skull and mandible as separate mesh objects.

## Existing repository evidence
- The canonical runtime skeleton is official Meta MHR v1.0.1 LOD0 with exactly 126 native joints.
- The rig manifest requires `c_head` and `c_jaw`.
- The skull extraction pipeline produces two separate objects: skull and mandible.
- The skull source is Open Anatomy 3D, pinned commit `c050aa7b1bc56ceed668199b01ea017341928d7b`, CC BY 4.0.
- The source model is Y-up and metre-scaled. MHR FBX-to-Blender and Unreal coordinate conversion must be measured, not assumed.
- The extracted skull reference is not yet attached to MHR and remains pending visual and UE5.6 validation.

## Required hierarchy
- Full body: canonical MHR-126 armature, unchanged.
- Cranium / skull mesh: follows native `c_head` through a separately calibrated rigid attachment transform.
- Mandible mesh: remains a separate object and follows native `c_jaw` through a separately calibrated rigid attachment transform.
- Teeth, tongue, facial morphs and expression runtime remain under their existing systems. Do not duplicate or replace them with geometry from the reference skull.
- The neck and spine remain the existing MHR chains. Do not add, rename, delete, or reparent native MHR joints.

## Critical distinction
"Unified" means one coordinated anatomical scene and hierarchy, not one welded static mesh. The cranium must follow head motion; the mandible must retain jaw articulation. Do not join the skull and mandible into one mesh, do not weld their vertices, and do not transfer skin weights from the source reference.

## Calibration gate
The attachment transforms are intentionally unresolved until both assets are imported into the same pinned Blender scene and the following are measured:
1. Source skull and mandible world-space bounds and landmarks.
2. MHR `c_head` and `c_jaw` world-space matrices in the canonical neutral pose.
3. Unit scale, up axis, forward axis, handedness and FBX/glTF import conversion.
4. Cranial alignment landmarks (at minimum a reviewed cranial base / foramen-magnum region and bilateral orbital or ear-region checks).
5. Mandibular alignment landmarks and hinge axis/condyle region.
6. Neutral-pose fit and jaw-open motion clearance.

No guessed translation, rotation, scale, bone offset, or joint pivot is allowed. The config must remain `pending` until these measurements are recorded with source, coordinate frame, reviewer and evidence.

## Validation gates
- Verify the source MHR armature still has exactly 126 native joints and identical names, hierarchy, bind pose and skin weights.
- Verify skull and mandible are two non-empty mesh objects with finite coordinates.
- Verify skull attachment target is exactly `c_head`; mandible target exactly `c_jaw`.
- Verify transforms are finite, positive-scale and sourced from a calibration record.
- Verify jaw motion at neutral, small-open and wide-open poses without skull drift or mandible fusion.
- Verify facial controls and expression runtime remain intact.
- Render front, side, rear, top, bottom and three-quarter views.
- Run Blender automated checks and visual review.
- UE5.6 import/runtime validation is a separate required gate; CI extraction success does not replace it.

## Rollback
All work occurs in a disposable anatomy-reference collection/scene. Never overwrite the canonical MHR source asset. If any rig contract differs, reject the integration and retain the skull as a standalone reference.
