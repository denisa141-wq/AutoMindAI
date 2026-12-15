# Avatar muscle system — MHR-126 integration status

## Anatomical coverage target

The anatomy plan retains these muscle groups as the coverage target.

Bilateral groups:
- Deltoid
- Biceps brachii and triceps brachii
- Forearm flexors and extensors
- Pectoralis major and latissimus dorsi
- Gluteus maximus
- Quadriceps and hamstrings
- Gastrocnemius and tibialis anterior

Central groups:
- Upper and lower rectus abdominis

## Current implementation

`assets/mhr_126_muscle_bindings.json` contains 26 coarse semantic muscle-to-MHR-segment mappings. These are registry entries, not anatomical origins, insertions, entheses, calibrated surface points or generated production meshes.

The earlier procedural muscle proxy geometry has been removed with its retired rig generator. No production muscle geometry is currently attached to the MHR mesh.

## Remaining work

- Calibrate origins and insertions directly on the native MHR surface.
- Record side, MHR segment identifiers, local coordinate frame and confidence for each attachment.
- Generate geometry only on disposable MHR duplicates.
- Validate blended skin weights, joint motion and deformation in Blender.
- Validate the result in UE5.6 before enabling runtime deformation.

No physical muscle simulation, sliding, fascia behavior or production corrective deformation is claimed.
