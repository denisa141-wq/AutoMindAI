# Avatar muscle system — stage 1

## Scope

This stage adds first-pass muscle contour volumes to the procedural GLB avatar. It is built on the full-body skeleton stage 2 branch and keeps the existing armature, face morphs and identity profile intact.

## Muscle groups

Bilateral groups:
- Deltoid
- Biceps brachii and triceps brachii
- Forearm flexors and extensors
- Pectoralis major and latissimus dorsi
- Gluteus maximus
- Quadriceps and hamstrings
- Gastrocnemius and tibialis anterior

Central groups:
- Upper and lower rectus abdominis

## Binding

Each contour volume is a separate smooth mesh, parented to the existing armature and weighted 100% to its primary deform bone. This guarantees a valid bone reference and predictable first-pass motion with the current rig.

## Known limitations

- These volumes are a visual and rigging foundation, not a complete anatomical muscle simulation.
- No tendon, fascia, muscle sliding, multi-bone weight blending or corrective shape keys are included.
- Single-bone weighting can cause visible gaps or intersections at joints during large rotations.
- Unreal Engine 5.6 import, material review and animation deformation must still be checked in the target runtime.

## Validation

The avatar CI regenerates the GLB with Blender 4.2.23, validates skin joint references and geometry, then runs the muscle source-contract regression test. The tests do not replace visual review in Unreal Engine.
