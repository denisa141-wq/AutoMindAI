# Native MHR-126 skeleton integration status

## Canonical rig

The only accepted full-body skeleton is the official Meta MHR v1.0.1 LOD0 rig.

- Exactly 126 canonical joints.
- Original FBX joint names, hierarchy, bind pose and skin weights are preserved.
- English and Russian display labels live in `assets/mhr_126_bone_catalog_ru.json`; labels never replace runtime identifiers.
- `assets/avatar_rig_manifest.json` requires the 126 canonical MHR joint names.
- The exporter fails closed if the source/exported joint set or hierarchy differs from the canonical catalog.

## Retirement decision

The former procedural avatar generator, its rig-specific validation tests, and the comparison pipeline have been removed from the active source branch. The Qt/Balsam path no longer generates or packages that rig. Do not restore it as a fallback.

This cleanup does not transfer its face, muscle or connective-tissue proxy geometry. Those assets were not validated on MHR and are not production deformation data.

## Verified native MHR checks

The GitHub Actions MHR workflow performs:

1. SHA-256 verification of the official seven-LOD FBX asset set.
2. Export of the canonical 126-joint GLB.
3. Import and hierarchy inspection of all seven LODs.
4. Read-only bind-pose audit.
5. Disposable-copy deformation validation.
6. MHR rig compatibility audit.
7. LOD0 skeleton preview.

A successful Blender audit does not prove UE5.6 runtime integration or real-time deformation.

## Anatomy status

- The 26-entry MHR muscle registry is coarse segment coverage only.
- Anatomical origins, insertions, entheses and surface coordinates remain uncalibrated.
- No production muscle, tendon or ligament geometry is attached to MHR.
- No skin-weight transfer from another rig is approved.

## Remaining release gates

- [ ] Import the canonical MHR-126 asset into UE5.6.
- [ ] Validate skeletal hierarchy, bind pose, Skin Weights and all LODs in UE5.6.
- [ ] Validate facial expression, gaze, jaw and tongue channels on the actual MHR mesh.
- [ ] Calibrate muscle and connective-tissue surface landmarks on MHR.
- [ ] Validate deformation on disposable copies before enabling runtime deformation.
- [ ] Test animation, IK, Physics Asset and retargeting on Windows hardware.

Do not mark skeleton integration complete until these gates pass.
