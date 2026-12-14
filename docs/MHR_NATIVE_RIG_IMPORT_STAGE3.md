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

The script imports LOD0 as `/Game/AutoMindAI/Characters/MHR/SK_MHR_Body`, then calls the documented UE 5.6 API `SkeletalMeshEditorSubsystem.import_lod(base_mesh, lod_index, source_filename)` for LOD1–LOD6 on that same SkeletalMesh. It checks the returned LOD index and fails on `INDEX_NONE` or any unexpected result.

Before adding LODs, the script validates the destination Skeleton against all 126 canonical names in `assets/avatar_rig_manifest.json`. It explicitly enables morph-target import and requires all 117 source morph targets to be present. After import it verifies exactly seven LODs and non-zero vertex counts for each LOD, then writes `ue56_mhr_import_report.json`.

The script refuses to continue if an existing destination asset does not match the canonical 126-bone rig and 117 morph targets. It does not rename bones, rebuild the hierarchy, modify source FBX files, transfer legacy weights or create a Physics Asset automatically.

## Required editor acceptance checks

- One shared MHR Skeleton assigned to the body SkeletalMesh.
- Seven LOD levels visible on the same SkeletalMesh.
- Skeleton Tree and reference pose match the supplied MHR rig (source audit reports 126 bones).
- All 117 morph targets are present and facial/corrective shapes are inspected.
- Preview representative joint poses.
- Inspect weight deformation, seams, normals, and LOD transitions.
- Confirm the legacy AutoMindAI rig remains unchanged.
- Create/review Physics Asset, IK Rig and retargeting only after the imported hierarchy and reference pose are confirmed.

## Verification boundary

The scripts are syntax-checked with Python's AST parser in the development environment. Blender and Unreal Editor are not installed in that environment, so actual FBX import, shared-Skeleton assignment, deformation, and LOD transition checks remain pending. Do not mark the avatar integration complete until the generated Blender report and UE editor checks are attached to the build record.

## MHR signed facial coefficients

Keep MHR signed coefficients in their native `[-1,+1]` range until a tested conversion is implemented. Do not feed signed values directly into a runtime face driver that clamps channels to `[0,1]`.
