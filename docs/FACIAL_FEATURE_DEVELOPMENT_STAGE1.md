# Facial feature development — stage 1

Status: anatomy and deformation contract established; mesh implementation and visual acceptance are pending the canonical MHR facial asset and verified facial landmarks.

## Scope

Develop the existing adult female AutoMindAI identity without changing its identity profile, native MHR-126 skeleton, bind pose, head proportions outside the named feature regions, skin weights, or existing expression pipeline.

### Nose
- Build one continuous nasal form integrated into the face surface: radix, bridge, dorsum, tip, columella, alar wings and paired nostril openings.
- Preserve bilateral asymmetry at a subtle level; avoid a detached primitive or a flat nostril decal.
- Check frontal width, profile projection, tip rotation, alar crease and nostril visibility from front, profile and three-quarter views.
- Keep static shape refinement separate from expression deformation. Dynamic channels are proposals until matched to actual MHR morph names.

### Ears
- Create left/right auricles with helix, antihelix, concha, tragus, antitragus, lobule and a readable external auditory opening.
- Attach to the head surface using measured landmarks; do not add or rename skeleton joints.
- Validate front, side and rear views, symmetry, intersections with hair and head silhouette.
- Ear geometry remains static in this stage; no unsupported cartilage simulation is claimed.

### Lips and perioral region
- Refine vermilion border, cupid's bow, philtrum columns, oral commissures and upper/lower lip volume.
- Preserve existing mouth-smile, mouth-frown, jaw-open, pucker and speech-viseme channels.
- Add corrective shapes only after the neutral mesh and existing target deformations are measured. Required review poses: neutral seal, bilabial closure, smile, frown, pucker/funnel, wide-open speech and asymmetric speech.
- Avoid lip/teeth intersections and gaps during jaw motion.

### Eyebrows
- Retain the identity profile's cool taupe color (#777985), softly arched shape, medium-full density and subtle left/right asymmetry.
- Keep the existing paired groom object names and 360-strand target per brow.
- Improve strand taper, flow direction, density gradient and skin contact; prevent floating roots and eyebrow/eyelid intersections.
- Preserve existing brow-down and inner-brow-up controls. Additional outer-brow controls require verified asset targets.

## Semantic feature channels (not yet bound)

The JSON manifest distinguishes desired semantics from verified asset targets. A semantic name must never be treated as proof that the corresponding morph exists in the imported MHR asset.

- Nose: noseWrinkleLeft/Right, nostrilDilateLeft/Right, noseSneerLeft/Right.
- Lips: upperLipRaiseLeft/Right, lowerLipDepressLeft/Right, lipPressLeft/Right, lipRollUpper, lipRollLower, mouthFunnel, mouthClose.
- Brows: browOuterUpLeft/Right, browDownLeft/Right, browInnerUpLeft/Right.

The current verified mapping remains the existing `assets/mhr_expression_map_v1.json`. New channels stay unbound until extracted from the exact licensed MHR asset and tested by stable name.

## Implementation gates

1. Obtain the exact canonical MHR facial mesh/GLB and record its SHA-256. Do not substitute a sample head or legacy 66-bone avatar.
2. Extract mesh topology, named morph targets, coordinate basis, head attachment landmarks and neutral-pose bounds.
3. Produce changes on a disposable mesh copy; retain the untouched source and compare vertex count, indices, normals, UVs, weights and all 126 joint records.
4. Implement one feature region at a time (nose, ears, lips, brows) with before/after front, profile and three-quarter renders.
5. Run GLB structural checks, morph-target inventory checks, Blender deformation tests and UE 5.6 import/animation tests.
6. Reject any result that changes the native skeleton, bind pose, skin weights or unrelated facial regions beyond documented tolerance.

## Current blockers

The repository has no verified canonical MHR facial mesh payload available to this task. The identity profile and rig contract exist, but they do not supply the actual editable facial surface or facial landmarks. Therefore this stage records the design and test contract only; it does not claim that nose, ear, lip or eyebrow geometry has already been modified.

## User-approved visual reference

A user-supplied portrait GIF is the visual target for the avatar's face and overall presentation. Treat it as an appearance reference, not as a source mesh or anatomical measurement.

Observed target characteristics:
- Adult feminine face with a softly tapered oval/heart-shaped lower face, balanced cheek volume and a defined but rounded chin.
- Nose: narrow, straight bridge; compact rounded tip; softly defined alar wings and natural nostril transitions. Avoid an exaggerated upturn or pinched nostrils.
- Ears: visible, proportionate auricles with a natural helix/antihelix silhouette; partially framed by hair. Earrings in the reference are styling, not required anatomy.
- Lips: medium-full, softly defined cupid's bow, fuller lower vermilion, muted natural rose tone; clear but not sharply outlined vermilion border.
- Brows: dark, medium-full, cleanly groomed, gently angled/arched, with a natural taper; preserve individual hair direction rather than a solid painted shape.
- Eyes and surrounding face: cool blue-grey eyes, balanced eyelids and subtle natural under-eye transitions. Keep the nose/lip/brow refinements coherent with this facial identity.
- Overall rendering: realistic skin and fine surface detail, restrained makeup, cool silver hair, dark futuristic clothing/background. These styling elements guide presentation but must not be baked into facial geometry.

Acceptance views: neutral front, profile and three-quarter, plus expression poses for lip seal, smile, pucker, jaw open and brow movement. Compare against the supplied portrait for overall likeness while preserving the native MHR rig and deformation data. Do not infer exact dimensions or hidden anatomy from this single portrait.
