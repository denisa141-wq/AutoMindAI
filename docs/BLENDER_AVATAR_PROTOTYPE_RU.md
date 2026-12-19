# AutoMindAI Blender prototype assembly

The GitHub Actions workflow `.github/workflows/blender-avatar-prototype.yml` rebuilds a review scene from the pinned official Meta MHR v1.0.1 LOD0 FBX and the exact audited Visible Human skull pair.

Outputs are uploaded as the `AutoMindAI-MHR126-SKULL-PROTOTYPE` workflow artifact:
- `AutoMindAI_MHR126_SKULL_PROTOTYPE.png` — rendered prototype preview with the native MHR-126 rig guides and separate cranium/mandible meshes.
- `AutoMindAI_MHR126_SKULL_PROTOTYPE.blend` — review scene that can be opened in Blender.
- attachment and render JSON reports;
- the anatomy registries and supporting Russian documentation;
- Meta MHR asset license text.

The cranium remains parented to `c_head`, the mandible to `c_jaw`; the native 126-joint hierarchy, body mesh and existing weights are protected. The prototype render uses copied preview mesh datablocks and helper geometry; it does not rewrite source STL files or skin weights.

Important: the skull attachment is provisional. STL units, axes, handedness and origin remain unknown; TMJ landmarks, occlusion and physiological articulation are not calibrated. The render is a visual prototype of the current scene, not proof of anatomical fit or production deformation. Unreal Engine 5.6 runtime remains `SKIPPED_BY_USER`.

To rebuild manually, run the workflow with GitHub Actions → Build Blender avatar prototype preview → Run workflow.
