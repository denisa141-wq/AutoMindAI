# MHR-126 anatomical landmark calibration

## Purpose

Create calibrated anatomical surface landmarks directly on the canonical Meta MHR v1.0.1 LOD0 mesh. The previous cross-rig comparison workflow is retired; calibration must not depend on a second skeleton or an automatic weight transfer.

## Input contract

- Canonical MHR-126 mesh and armature from the official LOD0 FBX.
- Immutable native joint names, hierarchy, bind pose and source skin weights.
- `assets/mhr_126_muscle_bindings.json` as a coarse segment coverage guide.
- Anatomical references with their required source attribution.

## Calibration requirements

For every muscle or connective-tissue attachment, record:

- anatomical structure identifier and side;
- origin and insertion surface points;
- associated MHR segment/joint identifiers;
- local and world coordinate frames;
- surface projection distance and confidence;
- source/reference and reviewer status;
- whether the attachment is approved for disposable-copy testing.

A segment mapping is not an anatomical attachment. Do not infer origins or insertions from bone names alone.

## Safety

- Never modify the source MHR FBX or canonical bind pose.
- Never write calibration coordinates into the source mesh.
- Do not enable runtime deformation from unreviewed coordinates.
- Test weights and deformation only on a disposable duplicate.
- Preserve the original MHR skin weights and compare before/after statistics.
- Reject non-finite coordinates, out-of-surface points, wrong-side assignments and implausible attachment distances.

## Exit criteria

The calibration stage is complete only when all required bilateral and central structures have reviewed surface landmarks, valid MHR segment references, reproducible coordinates and successful disposable-copy deformation tests. UE5.6 validation remains a separate release gate.
