# AutoMindAI — anatomy reference catalog, stage 1

Status: reference data only; no new anatomical geometry is accepted by this stage.

## Why this stage exists

The existing avatar generator creates broad low-poly muscle contour volumes and simple two-bone connective-tissue links. Those are useful placeholders, but they do not encode anatomical attachment landmarks, separate muscle heads, tendon paths or joint-specific deformation. The new JSON catalog records a conservative educational reference for the next geometry stage.

## Data contract

- Every muscle has an origin, insertion, action list, region, depth, fiber architecture and source identifiers.
- Bilateral muscles are instantiated on both sides unless a laterality exception is explicitly defined.
- Origins and insertions are descriptive anatomical landmarks, not guessed XYZ coordinates.
- A later rig-specific landmark map must resolve each attachment to actual scapula, clavicle, humerus, radius/ulna, pelvis, femur, tibia/fibula or foot landmarks.
- Multi-head muscles must remain separate geometry groups where their anatomy requires it.
- Muscle bellies must connect to their insertion through tendon geometry. A muscle volume must not be rigidly assigned to a single bone when it crosses a joint.
- The model is an educational/visual representation, not a medical reference or medically validated simulation.

## Next implementation order

1. Correct body proportions and create a consistent anatomical neutral pose.
2. Add scapula, clavicle and rib-cage landmarks to the skeleton.
3. Build the rotator cuff and shoulder girdle first; shoulder movement exposes major deformation errors.
4. Replace single-bone muscle spheres with shaped muscle bellies, head-specific groups and tendon paths.
5. Add normalized multi-bone skin weights and pose-space corrective shapes.
6. Validate elbow, wrist, hip, knee and ankle ranges with repeatable test poses.
7. Import to UE 5.6 and inspect the same pose suite in the target runtime.

## External references

- OpenStax Anatomy & Physiology 2e, muscular system and muscle architecture: https://openstax.org/books/anatomy-and-physiology-2e/pages/11-1-interactions-of-skeletal-muscles-their-fascicle-arrangement-and-their-lever-systems
- OpenStax Anatomy & Physiology 2e, pectoral girdle and upper limb muscles: https://openstax.org/books/anatomy-and-physiology-2e/pages/11-5-muscles-of-the-pectoral-girdle-and-upper-limbs
- OpenStax Anatomy & Physiology 2e, pelvic girdle and lower limb muscles: https://openstax.org/books/anatomy-and-physiology-2e/pages/11-6-appendicular-muscles-of-the-pelvic-girdle-and-lower-limbs
- Blender Studio rigging pipeline: weight painting and corrective shape keys are used after rig generation: https://studio.blender.org/tools/artist-guide/asset-creation/rigging
- Unreal Engine skeletal mesh skin weights: vertex influences are normalized and may be blended across bones: https://dev.epicgames.com/documentation/en-us/unreal-engine/skeleton-editing-in-unreal-engine

