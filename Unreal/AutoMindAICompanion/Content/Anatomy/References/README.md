# Anatomical reference meshes (UE 5.6)

This folder is the destination for the separately imported skull and mandible reference meshes.

## Import
1. Download the CI artifact `automindai-open-anatomy-skull-reference` from the successful **Open Anatomy skull reference import audit** workflow.
2. Extract `skull-reference-unreal.fbx` from the artifact.
3. In Unreal Engine 5.6, import the FBX into this folder as **Static Meshes**. Do not enable skeletal mesh import, skeleton assignment, animation import, or automatic collision generation.
4. Keep the two FBX mesh objects as separate assets (skull and mandible). Do not merge them.
5. Set them to hidden/not placed by default; use them only in an anatomy reference/inspection level until visual and scale validation is signed off.
6. Record the imported asset names, UE version, import settings and visual review result in the project validation report.

## Integration boundary
- These are educational anatomy reference meshes, not a production avatar or clinical model.
- They are not attached to the MetaHuman/MHR skeleton.
- Do not create a jaw bone binding, Control Rig constraint, skinning, retargeting or weight transfer in this stage.
- The canonical MHR skeleton remains exactly 126 bones. Its hierarchy, transforms, bind pose, mesh, skin weights, facial curves and existing expression components must not be changed.
- The skull/mandible assets must remain independently movable reference objects; later alignment work must use a disposable duplicate and a separately reviewed adapter.

## Provenance and license
Source: [Open Anatomy 3D](https://github.com/MervinR07/open-anatomy-3d), pinned commit `c050aa7b1bc56ceed668199b01ea017341928d7b`.
License: [Creative Commons Attribution 4.0 International](https://creativecommons.org/licenses/by/4.0/).

Required attribution:
> Anatomy: BodyParts3D © The Database Center for Life Science (CC BY 4.0);
> female organs: Human Reference Atlas 3D Reference Organs, HuBMAP (CC BY 4.0);
> female body: MakeHuman (CC0). Modified by open-anatomy-3d
> (https://github.com/MervinR07/open-anatomy-3d), CC BY 4.0.

The FBX is a derived export of the pinned GLB, with exact duplicate faces removed by the extraction pipeline. The upstream source is not modified.
