# Open Anatomy 3D — non-destructive integration preflight

Status: source verified; integration manifest added; binary import and visual validation are still pending.

## Pinned upstream source

- Repository: https://github.com/MervinR07/open-anatomy-3d
- Pinned commit: `c050aa7b1bc56ceed668199b01ea017341928d7b`
- Models: `anatomy-male.glb` (7,614,076 bytes) and `anatomy-female.glb` (8,134,732 bytes).
- Catalog: 147 named structures.
- Model/catalog license: CC BY 4.0. Preserve the full attribution below and indicate modifications.
- The upstream source states that models are for education and visualization, not diagnosis or clinical decisions.

## What the source actually contains

The catalog reports 28 entries in the `skeleton` system, 41 muscle entries, 41 organ entries, 22 vessel entries, 2 nerve entries, 12 joint hotspots and 1 skin entry.

The skeleton entries are named anatomical meshes/groups (for example skull, mandible, ribs, sternum, pelvis, femur, humerus and spine regions). The 12 joint entries are catalog hotspots whose centres are computed from adjoining bone ends; they are not articulated joint meshes.

**This is an anatomical visualization asset, not a confirmed replacement for AutoMindAI's articulated deform rig.** Do not infer a production skeleton/skin binding from the catalog alone. Existing AutoMindAI bones, facial rig, MHR bridge and expression components must remain intact.

## Import plan

1. Download the two GLB files and the upstream catalog from the pinned commit into a separate staging directory. Do not overwrite existing avatar assets.
2. Validate GLB v2 headers, declared file sizes, JSON chunk, buffer lengths and external dependencies.
3. Check whether the installed Blender 4.2+ glTF importer supports the upstream `EXT_meshopt_compression` extension. If not, decode the extension with a compatible glTF tool before Blender import; never silently drop compressed geometry.
4. Import each sex variant into its own Blender collection. Preserve original node names and system grouping. Create visibility collections for skeleton, muscles, organs, vessels, nerves and skin only after checking the actual node tree.
5. Inspect front, side and rear views; check scale (metres), Y-up conversion, mesh bounds, missing primitives, normals, materials and left/right placement.
6. Export a staging FBX/GLB and run the existing AutoMindAI asset validators.
7. Import into Unreal Engine 5.6 Win64 as a separate anatomy-reference asset. Verify orientation, scale, materials, section visibility and frame cost.
8. Only after these gates pass, design explicit mapping from anatomical mesh landmarks to the existing AutoMindAI rig. Do not bind meshes to guessed bone names or claim realistic muscle deformation without a deformation test.

## Acceptance gates

- Both source GLBs are intact and match the pinned source sizes.
- All 147 catalog entries parse; expected system counts and required skeleton keys match.
- No required mesh is silently missing after meshopt decoding/import.
- Female and male variants remain separate selectable assets.
- Existing avatar rig and facial/MHR components are unchanged.
- Blender visual inspection passes in three orthogonal views.
- Unreal Engine 5.6 Win64 import and preview pass.
- A separate rig-binding test passes before any anatomical mesh is attached to the live avatar.

## Upstream attribution — retain when redistributing models

> Anatomy: BodyParts3D © The Database Center for Life Science (CC BY 4.0);
> female organs: Human Reference Atlas 3D Reference Organs, HuBMAP (CC BY 4.0);
> female body: MakeHuman (CC0). Modified by open-anatomy-3d
> (https://github.com/MervinR07/open-anatomy-3d), CC BY 4.0.

Upstream attribution details and source notices:
- BodyParts3D 4.0 — https://dbarchive.biosciencedbc.jp/data/bodyparts3d/LATEST/
- Human Reference Atlas 3D Reference Organs — https://cdn.humanatlas.io/digital-objects/ref-organ/united-female/v1.10/
- MakeHuman — https://github.com/makehumancommunity/makehuman

Full license: https://creativecommons.org/licenses/by/4.0/
