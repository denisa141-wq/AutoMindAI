# MHR native FBX assets — Stage 4

> Historical status notice (superseded by the 2027-01-01 server audit): this report's statements that the seven FBXs are currently stored in Git LFS are not true of the present repository snapshot. The current checkout contains ordinary Git binary blobs, no LFS pointer files, no filter=lfs attribute for these paths, and no matching entries from git lfs ls-files. The seven source FBXs are present locally and were not altered during the avatar audit. Do not use the historical Stage4 persistence assertions as evidence of current LFS storage.

## Superseding audit — current server checkout

Verified in the current main checkout:
- git ls-files -s reports mode 100644 for the source FBX files.
- git check-attr -a reports no LFS filter for the source paths.
- git lfs ls-files reports no source FBX entries.
- All seven FBX binary files exist under the MHR SourceFBX directory.
- Source checksums are recorded in the avatar audit report.


## Verified source payload

Seven native FBX files (LOD0–LOD6) were extracted from the official Meta MHR v1.0.1 `assets.zip` archive. Their combined size is 47,679,104 bytes. Per-file byte sizes and SHA-256 digests are recorded in `MHR_FBX_SHA256_MANIFEST.json`.

## Historical Git LFS persistence claim (superseded)

The original Stage4 record stated that all seven FBX files had been committed as Git LFS objects and that `.gitattributes` tracked them. That statement does not describe the current server checkout and must not be used as evidence of present storage. The current verified state is ordinary Git binary blobs (mode 100644), with no `filter=lfs` attribute and no entries from `git lfs ls-files`. See the superseding audit above and `MHR_FBX_SHA256_MANIFEST.json`. The source files themselves remain present and their byte sizes/SHA-256 digests match the manifest.

## Import and validation

- `tools/import_mhr_native_rig.py` and `tools/blender_import_mhr_fbx.py` validate the original FBX rigs in Blender.
- `tools/import_mhr_lods_into_unreal.py` imports the checked-in files from the `SourceFBX/` directory into Unreal Engine.
- The Blender and source audits are not substitutes for UE 5.6 Editor import, bind-pose review, skin deformation, Physics Asset, IK/retargeting, and visual acceptance.
- The UE 5.6 Editor/runtime check remains a separate manual gate and must not be reported as passed until it is actually run.

The legacy 66-bone avatar remains separate. Do not automatically transfer its skin weights to the native 126-bone MHR rig.
