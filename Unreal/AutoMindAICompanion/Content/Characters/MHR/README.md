# Meta MHR source FBX files

The seven original Meta MHR v1.0.1 source files are stored in this repository at:

`SourceFBX/lod0.fbx` through `SourceFBX/lod6.fbx`

They are stored as ordinary Git binary blobs in the current repository snapshot (not Git LFS pointers; no matching LFS filter or LFS object entries are configured). The accompanying `SourceFBX/LICENSE.txt` preserves the upstream Apache-2.0 license and attribution. Do not replace these files with generated geometry or edit the source FBXs in place.

## Current repository storage status (2027-01-01)

A read-only check of the current server checkout confirmed that all seven FBXs are ordinary Git blobs (mode 100644), not Git LFS pointers. git lfs ls-files reports no entries for this directory, and git check-attr reports no filter=lfs rule for the FBX paths. The old Stage4 LFS-persistence report is historical and does not describe the current Git object storage. The files are present in this checkout and their byte sizes and SHA-256 values are recorded in MHR_FBX_SHA256_MANIFEST.json; the superseding storage audit is documented in docs/MHR_FBX_GIT_LFS_STAGE4.md.

## Canonical rig and validation

The source compatibility audit reports a native 126-bone rig across seven LODs, consistent bone hierarchy, source skin weights, and 117 shape keys (45 identity keys plus 72 facial-expression keys). These are source-asset audit results; they do not prove that the assets have been imported into Unreal Engine.

The Blender audit downloads and verifies the official Meta MHR v1.0.1 archive, imports all seven FBXs, and checks rig/mesh/weight structure. The Unreal import script expects the checked-in files under this `SourceFBX/` directory and imports them into `/Game/AutoMindAI/Characters/MHR`.

Run the Unreal script only inside the supported UE 5.6 Editor Python environment. UE 5.6 Editor/runtime validation is not performed by the repository's non-Editor CI checks. After import, review bind pose, skin deformation, Physics Asset, IK/retargeting, and visual deformation in the Editor before marking the avatar production-ready.

The legacy 66-bone avatar remains separate. Do not transfer its skin weights automatically to MHR: the rigs have different hierarchies and coordinate conventions, and an unvalidated transfer can damage deformation.
