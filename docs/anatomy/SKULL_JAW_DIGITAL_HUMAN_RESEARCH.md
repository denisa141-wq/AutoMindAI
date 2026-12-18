# AutoMindAI: skull/jaw and digital-human integration research

**Status:** isolated research prototype; not production integration. No AutoMindAI geometry or MetaHuman DNA was included in the three supplied archives.

## Source findings

### MetaHuman for Blender
The supplied source is GPL-3.0-or-later. Its README says it does not include MetaHuman characters, DNA files or textures; those remain subject to Epic's licence. The 1.1.0 release notes and `docs/neutral-pose.md` describe **Any Topology**: the MetaHuman head is wrapped to a reference head using placed landmarks while retaining its own vertices/faces, rig and expressions. This is a head-shape fitting workflow, not an STL skull-to-mandible registration or a proof that the AutoMindAI DNA/126-bone rig is compatible. It requires the user's own licensed MetaHuman assets and a compatible Blender installation.

### CraniumPy
The supplied source is Apache-2.0. Its README describes rigid registration using facial landmarks (sellion and left/right tragus), with optional non-rigid template fitting as a separate step. This is not a TMJ-specific solver and does not establish a correct mandibular hinge or condylar fit. Its automated landmarking is not assumed valid for the user's skull/jaw assets. Sample clinical data and templates are not included in this integration proposal.

### human-muscle-rig
The supplied README states **261 structures** (muscles, bones, tendons and fasciae) on a skeleton of **76 joints**. The project distinguishes MIT-licensed code from CC BY 4.0 anatomical data, which requires attribution. This is an anatomical reference/library, not a replacement for the AutoMindAI target rig.

## Proposed integration boundary

1. Keep the existing AutoMindAI facial, emotion, speech and avatar runtime components intact.
2. Keep the user's MetaHuman/DNA rig as the authoritative digital-human rig; do not replace it with the 76-joint human-muscle-rig skeleton.
3. Treat the cranium and mandible as separate meshes with source transforms and an explicit mandibular pivot/hinge.
4. Any global coordinate registration must be one shared rigid transform applied to both meshes. Never independently fit/scale the cranium and mandible to a template.
5. Validate TMJ/condyle geometry and articulation independently from facial surface fitting. A visually close surface is not proof of correct joint mechanics.
6. Use Any Topology only as a candidate workflow for fitting the MetaHuman head shape to a reference head. Run it on a copy and evaluate Fit Report, landmarks, eye/mouth closure, joints and DNA output before considering adoption.
7. Bring muscle/tendon data in as an auxiliary anatomical layer with an explicit mapping table to existing bones. Do not auto-transfer skin weights between different hierarchies.

## Local safety adapter

`tools/anatomy/skull_pair_guard.py` checks that the proposed shared registration is a finite, right-handed rigid 4x4 transform (no scale, shear or reflection), applies it to both object-world matrices, and verifies that the mandible-in-cranium relative transform is unchanged. It does not modify source files or infer missing coordinate systems.

Tests model two different object scales (0.089 and 0.061). They validate only the guard's matrix invariants, not the actual STL files or anatomy.

## Verification performed

- `python -m pytest -q -p no:cacheprovider tests/anatomy` — **3 passed** in the isolated local package layout.
- Source archives inspected for README, release notes, implementation notes and licence files.
- No Blender runtime integration test was run.
- No actual AutoMindAI skull STL, mandible STL, source Blender scene/object matrices, MetaHuman DNA or project runtime assets were supplied. Therefore no claims are made about actual mesh alignment, TMJ spacing, 126-bone runtime presence, skin weights or successful digital-human integration.

## Required inputs for the next validation stage

- Original skull and mandible files exported from the same Blender scene, preferably alongside the `.blend` scene.
- The source scene's units, axes and both objects' world matrices.
- Condyle/TMJ landmarks or an agreed anatomical reference.
- User-owned MetaHuman DNA/asset files and the precise rig version.
- Existing AutoMindAI avatar integration interfaces and current branch/commit context.

## Licence handling

Do not copy the MetaHuman for Blender add-on source into AutoMindAI without a separate GPL compatibility decision. Treat it as an external tool/workflow for now. Attribute human-muscle-rig's CC BY 4.0 data if any of that data is later reused; MIT code and CC BY data are separate. Review CraniumPy's Apache-2.0 notices and the provenance/licence of any bundled data before reuse.
