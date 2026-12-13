# MHR native rig: Blender validation and UE 5.6 shared LOD import

## Scope

AutoMindAI uses the supplied Meta MHR FBX files as the source rig. This workflow does **not** rebuild the skeleton, recreate skin weights, or retarget the body mesh. The existing AutoMindAI rig remains preserved as Legacy/Backup.

## Source asset placement

Place the seven original files in:

`Unreal/AutoMindAICompanion/Content/Characters/MHR/`

Required names: `lod0.fbx` through `lod6.fbx`.

The FBX files are not included in this source-only pull request. They must be added to the repository through the project's approved large-file storage process (prefer Git LFS) or supplied in the local working copy. The import scripts fail immediately if any file is absent. Keep the original MHR license and attribution with the source assets; review the license before redistribution.

## Step 1 — Blender native import validation

Run from the repository root with Blender 4.2+:

```powershell
blender --background --python tools/import_mhr_native_rig.py -- "Unreal/AutoMindAICompanion/Content/Characters/MHR" "build/mhr_blender_import"
```

The script imports each FBX without automatic bone orientation, saves one inspection `.blend` per LOD, and writes `mhr_native_import_report.json`. It checks that each LOD contains one armature and at least one mesh, compares bone names and parent hierarchy with LOD0, checks vertex groups against bones, and reports unweighted vertices and shape-key counts.

A PASS means the scripted import and structural checks passed. It does not prove that the body deforms correctly in animation.

## Step 2 — UE 5.6 shared SkeletalMesh

Enable the Editor Scripting Utilities / Python Editor Script Plugin as required by the installed UE build. Run `tools/import_mhr_lods_into_unreal.py` in the UE 5.6 Editor Python environment.

The script imports LOD0 as `/Game/AutoMindAI/Characters/MHR/SK_MHR_Body`, then calls the editor LOD import API for LOD1–LOD6 on that same SkeletalMesh. It does not intentionally create seven separate Skeleton assets. If the Python API signature differs, it stops with an explicit error.

## Required editor acceptance checks

- One shared MHR Skeleton assigned to the body SkeletalMesh.
- Seven LOD levels visible on the same SkeletalMesh.
- Skeleton Tree and reference pose match the supplied MHR rig (source audit reports 126 bones).
- Morph target/shape-key import behavior is inspected; source audit reports 117 shape keys, but Unreal import count must be measured.
- Preview representative joint poses and facial/corrective shapes.
- Inspect weight deformation, seams, normals, and LOD transitions.
- Confirm the legacy AutoMindAI rig remains unchanged.

## Verification boundary

The scripts are syntax-checked with Python's AST parser in the development environment. Blender and Unreal Editor are not installed in that environment, so actual FBX import, shared-Skeleton assignment, deformation, and LOD transition checks remain pending. Do not mark the avatar integration complete until the generated Blender report and UE editor checks are attached to the build record.

## MHR signed facial coefficients

Keep MHR signed coefficients in their native `[-1,+1]` range until a tested conversion is implemented. Do not feed signed values directly into a runtime face driver that clamps channels to `[0,1]`.
