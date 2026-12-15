# MHR native FBX assets — Stage 4

## Verified source payload

Seven native FBX files (LOD0–LOD6) were extracted from the supplied `assets.zip`.
Combined size: 47,679,104 bytes (sum of the seven verified per-file sizes). SHA-256 values are recorded in
`MHR_FBX_SHA256_MANIFEST.json`.

## Git LFS policy

The destination path is tracked by `.gitattributes`:
`Unreal/AutoMindAICompanion/Content/Characters/MHR/SourceFBX/*.fbx`.

## Upload status

The FBX binaries are **not included in this commit**. The GitHub integration available
for this workflow can create UTF-8 text files but cannot perform a Git LFS batch upload
or push binary objects. Do not commit LFS pointer files until the corresponding LFS
objects have been uploaded; otherwise the repository would contain broken references.

## Required local upload

From a clone with Git LFS installed and authenticated:

```powershell
git lfs install
New-Item -ItemType Directory -Force Unreal/AutoMindAICompanion/Content/Characters/MHR/SourceFBX
Copy-Item <extracted-payload>\lod*.fbx Unreal/AutoMindAICompanion/Content/Characters/MHR/SourceFBX/
git add .gitattributes MHR_FBX_SHA256_MANIFEST.json Unreal/AutoMindAICompanion/Content/Characters/MHR/SourceFBX/
git lfs ls-files
git commit -m "assets: add native MHR FBX LOD0-LOD6 via Git LFS"
git push
```

After upload, verify all seven LFS objects resolve from GitHub and compare their SHA-256
values with the manifest. Then run the Blender headless import validation and Unreal
Engine 5.6 import validation. The existing CI checks do not prove FBX import or skin
deformation correctness.
