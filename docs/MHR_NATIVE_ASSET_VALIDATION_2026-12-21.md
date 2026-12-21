# Native Meta MHR LOD validation — 2026-12-21

## Evidence
- Repository commit: `7c9cb52609b9f9eaf714f51c17390c09ca93773d`.
- GitHub Actions workflow: [Meta MHR real FBX import and rig compatibility audit](https://github.com/denisa141-wq/AutoMindAI/actions/runs/50744637877).
- Workflow run #1019: **completed / success** using Blender 4.2.23 LTS.
- The workflow downloaded the official Meta MHR v1.0.1 `assets.zip`, verified its bundled Apache-2.0 license, and checked all seven LOD FBX files against `MHR_FBX_SHA256_MANIFEST.json`.
- The workflow's explicit step to import all seven real FBX LODs and inspect rigs completed successfully. The report artifact is retained by GitHub Actions until 2027-01-20.

## LOD0 source rig and skin weights
- Native source armature: `body_world`; mesh: `body_mesh`.
- Bones: **126**, one root, canonical names preserved.
- Mesh: **73,639 vertices**, 147,274 polygons, 100 vertex groups.
- Shape keys: **117** (118 Blender keys including Basis).
- Weighted vertices: **73,639 / 73,639**; unweighted vertices: 0.
- Weight sums: min 0.9999999525, max 1.0000000484; max influences per vertex: **7**.
- Native bind-pose audit: **PASS**; maximum rest-pose vertex drift 2.77e-7 scene units; no source modifications.

## Exported canonical GLB correspondence
- GLB: 75,666 vertices, 126 joints, 117 morph targets.
- The 2,027 additional GLB vertices are split duplicates; the read-only correspondence audit matched every GLB vertex and every source vertex.
- Unmatched GLB/source vertices: **0 / 0**.
- Weight-mismatch vertices: **0**; maximum per-weight delta 1.1921e-7.
- Maximum position error: 9.7804e-7; no scale/rotation correction was required (derived scale 0.99999993, identity rotation).
- GLB skin audit: **PASS**; no out-of-range joint indices, negative weights, duplicate influences, zero-weight vertices or non-normalized vertices. Seven source influences preserved.
- Export and audits are read-only with respect to the source FBX; no skin-weight transfer was performed.

## Rig review flags
- Skeleton preview reports four very short segments: `l_foot`, `r_foot`, `l_wrist_twist`, `r_wrist_twist` (about 0.1 mm in the report's world scene units). They are review flags, not automatically classified as defects. Inspect their parent/child hierarchy and intended null/twist-anchor semantics before changing them.
- No zero-length bone was reported.
- Five facial preview views passed the clipping-quality check (0.0 clipped-pixel ratio).
- Morph target names remain generic (`shape_0` ... `shape_116`). Semantic facial-action mapping is **not** established by this audit.

## 175 cm calibration experiment
- A disposable duplicate reached 1.75 Blender scene units with a uniform scale factor 1.0136456.
- Source bone matrices, mesh vertices, weights and shape-key count were unchanged.
- The report explicitly assumes 1 Blender unit = 1 meter; FBX unit/import settings still require confirmation. This is a calibration experiment, not an approved production transform.

## Preservation and remaining gates
- The canonical native MHR-126 rig and its weights remain authoritative.
- The legacy 66-bone avatar was not retargeted or replaced.
- No muscle/tendon attachments were calibrated or applied.
- Blender headless import/audits: **PASS** in GitHub Actions.
- Unreal Engine 5.6 Editor/runtime import, shared Skeleton assignment, LOD screen-size transitions, animation deformation and Physics Asset: **NOT RUN / SKIPPED**. These are not inferred from Blender CI.
- Real hardware visual/animation acceptance: **NOT RUN**.

## Decision
The native MHR source set has passed the automated Blender-side import, bind-pose, weight, GLB correspondence and seven-LOD structural workflow. Do not edit the four short segments, remap morph targets, rescale production assets, or attach muscles until the corresponding semantic/visual checks are completed. Next required gate is UE 5.6 Editor validation on Windows with the same source assets and preserved MHR-126 Skeleton.
