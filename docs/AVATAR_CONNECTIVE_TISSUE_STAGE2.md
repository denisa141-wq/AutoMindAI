# Avatar connective-tissue system — stage 2

## Scope

Adds tapered tendon and ligament proxy meshes to the full-body rig. The links use two vertex groups and interpolate weights between adjacent deform bones, unlike the single-bone muscle contour volumes from the previous stage.

## Included structures

Bilateral proxy links:
- Medial and lateral elbow collateral bands
- Wrist retinaculum band
- Medial and lateral knee collateral bands
- Patellar tendon
- Achilles tendon

## Deformation

Each link is generated as a tapered ring mesh. Vertex weights interpolate linearly from the first bone at the start to the second bone at the end. This is a skinning approximation intended to keep each link attached across a joint during basic motion.

## Limitations

- These are visual proxy structures, not a medically validated anatomical model.
- No tendon wrapping, ligament tension solver, collision constraints or nonlinear stretch is implemented.
- Unreal Engine 5.6 import and joint-motion review remain necessary.
