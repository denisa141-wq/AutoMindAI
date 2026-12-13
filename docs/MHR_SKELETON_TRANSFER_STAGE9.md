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
- [ ] Extract and archive the complete audit report for detailed transform review.
- [ ] Compare bind/rest transforms, local axes and segment lengths for each mapped pair.
- [ ] Build duplicate staging skeleton and transfer weights.
- [ ] Validate symmetry, joint motion, deformation and all LODs in Blender.
- [ ] Validate skeleton, Physics Asset, IK, animation retargeting and morph integration in UE5.6 Win64.

## Exit criteria

The skeleton is not considered transferred until all unchecked gates above pass. If a mapping is ambiguous or transform-incompatible, leave that joint on the legacy rig and report it; do not guess.
