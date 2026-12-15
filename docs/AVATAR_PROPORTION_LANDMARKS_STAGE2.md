# Avatar proportion and landmark contract — Stage 2

## Purpose

This stage defines a measurable human-proportion target and named anatomical landmarks before any mesh coordinates are changed. It is a guardrail for the next geometry pass, not a claim that the current generated avatar is anatomically correct.

## Current issue

The existing procedural asset uses a head ellipsoid with a vertical diameter of about 1.20 units in a total character height of about 2.45 units. That is roughly 49% of the current stature and is visibly far outside a realistic adult-human proportion range. The head and face are also referenced by many dependent objects: facial morph meshes, eyes, brows, hair, jaw, neck, and animation bones. A blind global scale would misalign those systems.

## Target profile

The machine-readable targets are in `assets/avatar_proportion_profile.json`. The initial neutral reference target is a head height of approximately 13.3% of stature, with an allowed design band of 12.5–14%. Shoulder breadth, pelvis breadth, torso length, and limb lengths are expressed as stature ratios. These are art-direction guardrails for a neutral base reference, not population reference data or medical measurements. Additional body-morphology presets should be separate and selectable.

## Required landmarks

The profile names normalized vertical landmarks for vertex, chin, cervical notch, bilateral acromia, xiphoid, umbilicus, iliac crests, greater trochanters, knees, ankles, and heels. The next geometry pass must add explicit X/Y coordinates and named rig-space transforms for these landmarks. Bilateral landmarks must be mirrored only where anatomy and pose permit; asymmetry controls must remain possible.

## Safe implementation order

1. Preserve the current avatar output as a baseline artifact.
2. Add a coordinate/landmark layer and proportion validator without changing the mesh.
3. Build a new proportioned base body and head as separate geometry objects.
4. Transform facial components and all face-space attachments through one shared head transform.
5. Refit hair and eyebrow strands to the transformed head surface.
6. Rebuild clavicle/scapula/thorax/pelvis landmarks and connect the muscle reference catalog to those landmarks.
7. Recompute normalized multi-bone skin weights and add corrective shapes for shoulders, elbows, hips, and knees.
8. Export GLB, inspect front/side/three-quarter previews, run Blender validation, then import and inspect in UE 5.6.

## Acceptance gates

- Head-height/stature ratio falls within the profile band.
- Shoulder and pelvis breadth fall within profile bands.
- Required landmarks exist in exported asset metadata and are finite.
- Facial morph names and viseme controls remain present.
- Eye pivots, jaw, brows, hair and teeth remain aligned after head transformation.
- Skin weights are finite, non-negative and normalized per vertex.
- No mesh is declared production-ready based only on source-contract tests.
- UE 5.6 native import/animation validation is reported separately from Blender/GLB checks.

## Evidence and limitations

OpenStax is used for anatomical structure and muscle function context, not numeric anthropometric norms. Blender Studio and Epic documentation inform rigging and skin-weight implementation. This stage intentionally does not invent precise attachment coordinates or claim clinical validation.
