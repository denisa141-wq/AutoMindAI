# Real user skull pair attached to Meta MHR-126

The Blender workflow builds a new scene from the exact audited user STL pair and official Meta MHR v1.0.1 LOD0, then attaches the separate cranium and mandible objects to native MHR bones.

- Cranium is bone-parented to body_world/c_head.
- Mandible is bone-parented to body_world/c_jaw.
- World transforms are preserved; no scale, translation, rotation, or registration is guessed.
- A real Blender dependency-graph pose test verifies that changing c_jaw moves the mandible while the cranium remains stationary, then restores the neutral pose.
- The workflow verifies MHR-126 rest-bone hierarchy/matrices, source mesh vertices/faces, and existing MHR body geometry/weights remain unchanged.
- The meshes remain separate; no welding or skin-weight transfer occurs.

This is a provisional technical attachment, not final anatomical calibration. STL units, axes, handedness and origin remain unconfirmed; neutral occlusion, bilateral condyle/fossa landmarks, physiological hinge axis, disc sliding, and UE 5.6 runtime remain pending.
