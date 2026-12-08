# Avatar oral anatomy: teeth, gums and tongue

## Requirement

The AutoMindAI avatar must have a visibly modelled mouth interior. Teeth and tongue are first-class 3D geometry, not painted textures or a dark mouth placeholder. They must remain anatomically plausible in neutral speech, smiling, laughing and wide jaw opening.

## Geometry

- Build separate upper and lower dental arches with individual tooth crowns and subtle gum margins.
- Include incisors, canines, premolars and molars with appropriate relative size and curvature. The front six teeth must read clearly in a close-up; posterior teeth must remain visible at wider jaw opening.
- Give teeth an enamel material with restrained highlights, natural off-white variation and roughness. Avoid pure white, uniform blocks or a single flat tooth strip.
- Add gum geometry in a natural muted pink. Gum meshes must meet the tooth roots without visible gaps or intersections.
- Model a tongue with a rounded tip, visible dorsum and believable thickness. Use a separate tongue mesh and a moist but non-plastic material.
- Keep the mouth cavity dark enough to provide depth, but do not let it obscure the teeth or tongue.

## Rigging and animation

- Upper dental arch follows the head/maxilla and remains stable.
- Lower dental arch follows the mandible/jaw. It must translate and rotate with jaw opening, not remain fixed to the skull.
- Tongue is independently deformable and supports at minimum: rest, forward extension, tip raise, tip lower and curl. Speech animation may blend these controls with visemes.
- Jaw opening must expose the dental arches and tongue progressively. Teeth must not float, pass through lips, or intersect each other.
- Lip closure, smile, pucker and wide-open speech poses must preserve plausible contact between lips, teeth and mouth cavity.
- Oral articulation is driven by the same timestamped viseme/audio animation stream as the face. Emotion morphs are blended separately and must not override speech articulation.

## Validation / acceptance

1. Render neutral, smile, small-open, wide-open, tongue-forward and tongue-raised close-ups.
2. Confirm separate upper/lower tooth meshes, gum meshes and tongue mesh exist in the exported GLB.
3. Confirm lower teeth follow the jaw and tongue controls change the rendered silhouette.
4. Check for visible gaps, z-fighting, self-intersections, floating teeth and clipping through lips across the animation range.
5. Export morph names in the semantic manifest and validate that the target runtime can address them.
6. Add automated checks for required mesh/object names, materials, shape keys and non-zero visual deformation. A passing build must not be treated as proof of visual quality; retain preview renders for review.

## Quality target

The final UE5 character uses a high-quality dental/tongue asset appropriate for close-up photorealistic conversation. The current procedural GLB is a validation proxy only; it must not be described as the final maximum-quality character. The final rig mapping must be based on the actual licensed character rig, with explicit mappings for jaw, tongue, teeth visibility and visemes.
