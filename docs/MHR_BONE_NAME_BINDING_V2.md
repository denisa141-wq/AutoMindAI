# MHR Bone Name Binding v2

## Purpose
Resolve muscle attachment references against exact names in the imported Meta MHR skeleton. This is deterministic name resolution, not anatomical inference.

## Rules
- Exact imported bone names resolve to themselves.
- Alternate names are accepted only through an explicit alias table.
- Unknown names, duplicate imported names, and ambiguous alias assignments are rejected.
- No fuzzy matching, side inference, automatic left/right swapping, or silent fallback.
- Each muscle route stores origin and insertion bone names plus local coordinates.
- Non-finite coordinates are rejected.
- Name resolution alone never enables deformation. This resolver has no API to mark a route calibrated; a separately validated calibration artifact and review gate are required before any future deformation integration.
- The module does not modify the 126-bone skeleton, bind pose, mesh, skin weights, or current MuscleSystem API.

## Integration boundary
This module is standalone. The existing coarse muscle-binding JSON remains metadata-only. The archived mhr_binding implementation is not copied over the current runtime path without review. Archive reference definitions and tendon data remain a separate compatibility task.

## Required validation
1. Load exact names from imported MHR LOD0 and assert 126 bones.
2. Populate and review an explicit canonical-name/alias table.
3. Resolve every origin and insertion reference and report unresolved names.
4. Calibrate local attachment coordinates on native MHR surface with side and coordinate-frame metadata.
5. Visually inspect a disposable duplicate in Blender.
6. Keep deformation disabled until independent deformation and collision checks pass.
