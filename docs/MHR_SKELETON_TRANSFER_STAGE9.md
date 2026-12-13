# Stage 9 — MHR skeleton transfer contract

## Decision

Use the official Meta MHR v1.0.1 rig as the target body-rig source for the new avatar pipeline. Keep the existing AutoMindAI articulated rig and its bind pose unchanged as a rollback source under the legacy asset set. The current commit establishes a deterministic mapping contract; it does not yet replace the production mesh or transfer skin weights.

## Existing AutoMindAI rig baseline

The current rig manifest describes a full-body semantic skeleton with axial chain, bilateral arms, hands, fingers, legs and feet. It also retains face, eye, jaw and hair controls. Stages 3–4 add first-pass muscle contour volumes and connective-tissue proxy links; those are explicitly not a production anatomical simulation.

The MHR audit already checks seven imported FBX LODs, bone hierarchy, vertex-group references and weight statistics. Its alias table is the source of truth for the 47 explicit body-joint mappings in `assets/mhr_skeleton_mapping_v1.json`.

## Transfer rules

1. Never rename or overwrite the legacy armature in place.
2. Duplicate the MHR source into a staging collection and preserve the original FBX/GLB.
3. Apply the explicit mapping contract only. Hair remains on the existing AutoMindAI secondary rig unless a separate validated mapping is supplied.
4. Do not copy weights until rest transforms, local axes, bone lengths and parent chains have been compared.
5. Perform weight transfer on a duplicate mesh. Keep source weights and legacy mesh available for rollback.
6. Treat Open Anatomy as a CC BY 4.0 anatomical reference layer, not a rigged replacement. Preserve its attribution.
7. Do not treat normalized weights or a successful CI audit as proof of realistic deformation.

## Current status

- [x] MHR audit across LOD0–LOD6 merged and CI passed.
- [x] Explicit semantic mapping contract created for 47 body joints.
- [x] Legacy preservation and rollback policy documented.
- [x] Generate and upload the full Blender/compatibility report bundle as the GitHub Actions artifact `automindai-mhr-rig-compatibility-audit` (30-day retention; run 49064020004). The bundle includes all seven per-LOD reports, the compatibility JSON, the Blender inspection scene and the first skeleton preview.
- [ ] Preserve the full report bundle in long-term project storage before the 30-day Actions artifact expires.
- [ ] Compare bind/rest transforms, local axes and segment lengths for each mapped pair.

## Verified audit findings (Blender 4.2.23)

- All seven official MHR LOD FBXs import; each contains one mesh and one armature with 126 bones.
- The current AutoMindAI GLB baseline contains 66 skin joints; MHR contains 126 rig bones. These are animation-rig joint counts, not the 206 bones of the adult human anatomical skeleton. More rig bones improve realism only when they represent useful articulation and have validated weights/constraints.
- Bone names and parent hierarchy are consistent across all seven LODs; the hierarchy has one root and no missing parent links or cycles.
- All mesh vertices have finite, normalized weights; no unweighted vertices were reported.
- 47/47 required body-joint aliases match by name. Eight AutoMindAI hair joints remain explicitly preserved as secondary rig controls.
- The expression contract maps 14/18 required facial targets. Four tongue targets are not supplied by the MHR expression map.
- The target-only node `Neck_02` is not present under that exact name in MHR. Do not silently alias it to a neck twist helper.
- The report status remains `REVIEW_REQUIRED`: name matches and normalized weights do not prove rest-pose, axis, bind-transform or deformation equivalence. Weight transfer and UE5.6 validation have not been performed.
- [ ] Build duplicate staging skeleton and transfer weights.
- [ ] Validate symmetry, joint motion, deformation and all LODs in Blender.
- [ ] Validate skeleton, Physics Asset, IK, animation retargeting and morph integration in UE5.6 Win64.

## Exit criteria

The skeleton is not considered transferred until all unchecked gates above pass. If a mapping is ambiguous or transform-incompatible, leave that joint on the legacy rig and report it; do not guess.
