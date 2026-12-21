# Meta MHR source FBX files

The seven original Meta MHR v1.0.1 source files are stored in this repository at:

`SourceFBX/lod0.fbx` through `SourceFBX/lod6.fbx`

They are tracked with Git LFS. The accompanying `SourceFBX/LICENSE.txt` preserves the upstream Apache-2.0 license and attribution. Do not replace these files with generated geometry or edit the source FBXs in place.

## Canonical rig and validation

The source compatibility audit reports a native 126-bone rig across seven LODs, consistent bone hierarchy, source skin weights, and 117 shape keys (45 identity keys plus 72 facial-expression keys). These are source-asset audit results; they do not prove that the assets have been imported into Unreal Engine.

The Blender audit downloads and verifies the official Meta MHR v1.0.1 archive, imports all seven FBXs, and checks rig/mesh/weight structure. The Unreal import script expects the checked-in files under this `SourceFBX/` directory and imports them into `/Game/AutoMindAI/Characters/MHR`.

Run the Unreal script only inside the supported UE 5.6 Editor Python environment. UE 5.6 Editor/runtime validation is not performed by the repository's non-Editor CI checks. After import, review bind pose, skin deformation, Physics Asset, IK/retargeting, and visual deformation in the Editor before marking the avatar production-ready.

The legacy 66-bone avatar remains separate. Do not transfer its skin weights automatically to MHR: the rigs have different hierarchies and coordinate conventions, and an unvalidated transfer can damage deformation.
