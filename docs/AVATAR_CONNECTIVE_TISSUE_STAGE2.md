# Avatar connective tissue — MHR-126 integration status

## Anatomical coverage target

The anatomy plan includes:
- Medial and lateral elbow collateral ligaments.
- Wrist retinaculum.
- Medial and lateral knee collateral ligaments.
- Patellar tendon.
- Achilles tendon.

These names define a coverage target only; they do not indicate that production meshes or attachments exist.

## Current implementation

The former procedural tendon and ligament proxy meshes have been removed with their retired rig generator. No validated tendon or ligament geometry is currently attached to the native MHR-126 mesh.

## Required calibration and validation

For each structure, define anatomical origins and insertions on the MHR surface, identify the associated native MHR segments, record local coordinate frames, and review the points anatomically. Generate and weight geometry only on disposable duplicates.

No tendon wrapping, ligament tension solver, collision constraints, nonlinear stretch or production connective-tissue deformation is implemented. UE5.6 import and joint-motion review remain mandatory.
