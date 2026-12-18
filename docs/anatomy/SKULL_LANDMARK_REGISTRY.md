# Skull landmark registry and review gate

Status: schema and validator implemented; all anatomical landmarks remain unreviewed. This registry does not claim that any coordinate or anatomical side has been established.

## Purpose

Record the minimum cranial and bilateral TMJ landmarks needed before the rigid landmark-registration utility can be used on the supplied skull STL pair. The registry deliberately starts with null coordinates and pending review states. It is not a segmentation, landmark detector, or anatomical diagnosis.

## Required landmarks

- Nasion, bregma and basion on the cranial reference.
- Left and right mandibular condyles on the mandible.
- Left and right temporal articular surfaces on the cranial reference.

The STL axis-side labels are not anatomical left/right. The registry therefore marks the two paired structures as anatomically unverified until the export orientation is confirmed and the landmarks are reviewed on the actual geometry.

## Coordinate and registration gates

STL does not encode physical units, axis orientation, handedness or origin. The registry keeps all four as UNKNOWN. Bounds, approximate human dimensions, the candidate X symmetry plane and nearest-surface distances must not be used to fill these fields.

After independent source/export evidence establishes the frame, a reviewer may enter each landmark as a numeric 3-vector in the source STL coordinate frame and the same documented physical unit. Each entry must include reviewer and evidence. Do not mix points from the recovered Blender calibration scene/GLB with the user STL pair.

Only after all landmarks are reviewed may the Kabsch utility be run on paired homologous points. Use a disposable scene, retain per-point residuals, and inspect bilateral condyle-to-fossa fit, neutral occlusion and jaw articulation. The transform is diagnostic until visual acceptance.

## Automated checks

Run:

```bash
python -m pytest -q -p no:cacheprovider tests/anatomy/test_skull_landmark_registry.py
python tools/anatomy/validate_skull_landmark_registry.py
```

The validator rejects guessed units, inferred left/right from raw X, scale/non-rigid fitting, source-mesh mutation, MHR rig/weight changes, incomplete landmark sets and coordinates entered for unidentified points.

## Protected invariants

- Preserve original STL files and geometry.
- Preserve official MHR-126 joints, hierarchy, rest/bind pose and skin weights.
- Preserve facial runtime, muscles and tendons.
- Do not infer a jaw pivot from `c_jaw`, a centroid, AABB or symmetry plane.
- Unreal Engine 5.6 Editor/runtime remains SKIPPED_BY_USER and is not a passed validation.
