# MHR anatomy calibration — current status

The former comparison/staging workflow that depended on a separate procedural avatar rig has been retired and removed from the active source branch.

The native MHR-126 rig is the only accepted body skeleton. The source FBX, canonical joint identifiers, hierarchy, bind pose and skin weights must remain unchanged during anatomy work.

## Current registry

`assets/mhr_126_muscle_bindings.json` contains 26 coarse muscle-to-segment mappings. These identify approximate MHR segment coverage only. They are not anatomical origins, insertions, entheses, joint centers or calibrated attachment coordinates.

## Not implemented

- No production muscle meshes attached to MHR.
- No validated tendon or ligament attachments.
- No muscle sliding or physical tension simulation.
- No automatic skin-weight transfer.
- No production deformation claim.

## Required next work

Build an MHR-only anatomical landmark dataset from the native mesh surface, review each attachment region, and validate deformation on a disposable duplicate. Keep the canonical MHR source untouched. Enable runtime deformation only after the surface landmarks, weight distributions and joint-motion tests pass.
