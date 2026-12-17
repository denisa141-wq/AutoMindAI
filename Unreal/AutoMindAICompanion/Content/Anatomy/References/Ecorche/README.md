# Écorché anatomical reference assets (UE 5.6)

This folder is reserved for the separately imported Écorché anatomical reference model. It is not part of the live MetaHuman/MHR avatar.

## Obtain the import package

1. Open the successful GitHub Actions run for “Écorché anatomy reference import”.
2. Download the artifact named automindai-ecorche-anatomy-reference.
3. Keep the original GLB, catalog, license, attribution, checksums and import report together.
4. Import ecorche-reference-unreal.fbx into this folder as Static Meshes.
5. Disable Skeletal Mesh, skeleton assignment, animation import and Combine Meshes.
6. Keep objects separate; do not merge the anatomy into the existing avatar mesh.

## Scope

The pinned source contains 198 bone meshes, 42 cartilage meshes, 159 deep muscle meshes and 203 superficial muscle meshes (634 catalog entries including teeth and eyes). It is one adult male in anatomical pose and is not rigged.

Tendon/aponeurosis transitions are vertex-colour regions on some muscle surfaces, not a complete set of independent tendon meshes. Ligaments, joint capsules, organs, vessels, nerves and skin are not included. See docs/ECORCHE_ANATOMY_INTEGRATION_RU.md.

## Non-destructive boundary

- Keep this model in a separate reference collection/level.
- Do not attach it to MHR or use it to replace MHR-126.
- Do not transfer skin weights or create guessed bone bindings.
- Do not alter the current MHR bind pose, hierarchy, transforms, facial curves or expression components.
- Keep the CC BY-SA 4.0 license and full attribution with all redistributed mesh derivatives.
- Do not treat this educational model as a clinical asset.
