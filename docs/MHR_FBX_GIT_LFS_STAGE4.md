# MHR native FBX assets — Stage 4

## Verified source payload

Seven native FBX files (LOD0–LOD6) were extracted from the official Meta MHR v1.0.1 `assets.zip` archive. Their combined size is 47,679,104 bytes. Per-file byte sizes and SHA-256 digests are recorded in `MHR_FBX_SHA256_MANIFEST.json`.

## Git LFS persistence status

All seven original FBX files are now stored in the repository as Git LFS objects at:

`Unreal/AutoMindAICompanion/Content/Characters/MHR/SourceFBX/lod0.fbx` through `lod6.fbx`.

The directory also contains the upstream `LICENSE.txt`. The `.gitattributes` rule tracks the seven FBX files with Git LFS. The persistence workflow downloads the official archive, verifies every file's size and SHA-256 digest, checks LFS tracking, and commits the assets. The main-branch LFS pointers were checked against the manifest after the persistence change was merged.

## Import and validation

- `tools/import_mhr_native_rig.py` and `tools/blender_import_mhr_fbx.py` validate the original FBX rigs in Blender.
- `tools/import_mhr_lods_into_unreal.py` imports the checked-in files from the `SourceFBX/` directory into Unreal Engine.
- The Blender and source audits are not substitutes for UE 5.6 Editor import, bind-pose review, skin deformation, Physics Asset, IK/retargeting, and visual acceptance.
- The UE 5.6 Editor/runtime check remains a separate manual gate and must not be reported as passed until it is actually run.

The legacy 66-bone avatar remains separate. Do not automatically transfer its skin weights to the native 126-bone MHR rig.
