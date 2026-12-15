# Avatar proportion correction — Stage 4 engineering plan

## Scope

This stage records the source-level geometry audit and defines a safe correction sequence. It deliberately does not modify the generated mesh. The current generator contains many face-space attachments expressed as absolute coordinates; changing only the head ellipsoid or scaling the Head bone would misalign facial components, hair, eye pivots, jaw, teeth, and morphs.

## Verified source findings

The current generator uses:
- A head base ellipsoid named `Face_Morphs`, centered at Z=1.98 with radii (0.47, 0.405, 0.60), giving a source head height of 1.20 units.
- A head deform bone from Z=1.80 to Z=2.45.
- A torso base ellipsoid named `Uniform torso`, centered at Z=0.83 with radii (0.55, 0.30, 0.73).
- Facial features, eyes, eyelids, nose, mouth, ears, hair cap and hair cards placed with independent absolute coordinates.
- Muscle contour volumes built as separate ellipsoids and assigned rigidly to one bone in `create_muscle_volume`.
- Tendon/ligament links represented by tapered proxy meshes with linear weights between two bones; the source itself labels these as proxies, not medical anatomy.
- Arm and leg surface volumes that are still simplified primitives, not continuous production anatomy.

The Stage 3 exported-GLB measurement established the measurement pipeline and passed CI. It did not alter geometry and did not prove the target ratio is met.

## Correction strategy

1. Preserve the current GLB and preview renders as immutable baseline artifacts.
2. Introduce a single normalized body-coordinate specification and named landmarks in generator space.
3. Build a new neutral body blockout from those landmarks: cranium, jaw, neck, thorax, pelvis, upper/lower limbs, hands and feet as separately measurable regions.
4. Define one explicit head-space transform. Apply it consistently to the face mesh, lower-face mesh, eye pivots and components, eyelids, brows, nose, mouth, ears, teeth, tongue, hair roots/cards, and all facial animation targets.
5. Keep the rig rest pose and all face-space attachments in the same transformed coordinate frame. Do not scale only the Head bone or only the face mesh.
6. Replace single-bone rigid weighting on torso and muscle volumes with normalized multi-bone weights at anatomical transitions. Preserve separate corrective shapes for shoulders, elbows, wrists, hips and knees.
7. Replace muscle proxy ellipsoids incrementally with surface-following muscle groups whose origin/insertion landmarks are explicitly named. Anatomical descriptions remain references; no attachment XYZ is inferred from text alone.
8. Replace tendon/ligament proxy links only after joint landmarks and motion tests exist. Do not label proxy geometry as anatomically complete.
9. Export GLB and validate bounds, named landmarks, skin weights, morph names, neutral pose, and front/side/three-quarter visual QA.
10. Validate import, retargeting and animation in Unreal Engine 5.6 on a runner with UE 5.6 installed. Blender/Qt CI is not a substitute for native UE validation.

## Acceptance criteria for the geometry implementation PR

- Head height / total stature is inside the profile target band 0.125–0.14.
- Head width, biacromial width, pelvis width, torso length and limb lengths are measured from named landmarks, not guessed from object names.
- All required normalized landmarks are exported and finite.
- Face components remain registered after the head-space transform.
- Existing facial morph and viseme names remain available.
- Every deform vertex has finite, non-negative weights summing to 1 within tolerance.
- Joint deformation is visually reviewed at neutral, flexed and extended poses.
- No medical-accuracy claim is made; the target is a production-quality visual avatar.

## Explicit non-goals

This plan does not claim the current model has realistic human proportions. It does not claim medical validation, complete muscle anatomy, clinically accurate tendon paths, or successful native Unreal Engine 5.6 validation. It does not change or replace the existing skeleton, muscle assets, or current GLB baseline.
