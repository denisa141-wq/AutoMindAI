# AutoMindAI: skull/jaw and digital-human integration research

**Status:** isolated research prototype; not production integration. The original cranium and mandible STL files and the anatomy bundle containing `skull_mhr_calibration.blend` plus its JSON audit report were recovered. The Blender scene binary has not been opened in this execution environment because Blender is not installed.

## Source findings

### MetaHuman for Blender
The supplied source is GPL-3.0-or-later. Its README says it does not include MetaHuman characters, DNA files or textures; those remain subject to Epic's licence. The 1.1.0 release notes and `docs/neutral-pose.md` describe **Any Topology**: the MetaHuman head is wrapped to a reference head using placed landmarks while retaining its own vertices/faces, rig and expressions. This is a head-shape fitting workflow, not an STL skull-to-mandible registration or a proof that the AutoMindAI DNA/126-bone rig is compatible. It requires the user's own licensed MetaHuman assets and a compatible Blender installation.

### CraniumPy
The supplied source is Apache-2.0. Its README describes rigid registration using facial landmarks (sellion and left/right tragus), with optional non-rigid template fitting as a separate step. This is not a TMJ-specific solver and does not establish a correct mandibular hinge or condylar fit. Its automated landmarking is not assumed valid for the user's skull/mandible assets. Sample clinical data and templates are not included in this integration proposal.

### human-muscle-rig
The supplied README states **261 structures** (muscles, bones, tendons and fasciae) on a skeleton of **76 joints**. The project distinguishes MIT-licensed code from CC BY 4.0 anatomical data, which requires attribution. This is an anatomical reference/library, not a replacement for the AutoMindAI target rig.

## Existing recovered scene findings

The recovered `skull_mhr_calibration.blend` is 125,968,812 bytes. Its accompanying JSON report (Blender 4.2.23 LTS) describes a 126-joint `body_world` rig, separate cranium and mandible geometry islands in one Blender mesh object, and rigid vertex-group bindings to `c_head` and `c_jaw`. It explicitly records `transforms_calibrated=false`, `objects_parented=false`, `jaw_pivot_validation=PENDING_REVIEW`, `neutral_alignment=PENDING_REVIEW`, and `jaw_articulation=PENDING`. The rig signature, body weights and source geometry signatures were reported stable during the earlier import. These are report findings only; the .blend itself has not been opened in this environment.

## Proposed integration boundary

1. Keep the existing AutoMindAI facial, emotion, speech and avatar runtime components intact.
2. Keep the user's MetaHuman/DNA rig as the authoritative digital-human rig; do not replace it with the 76-joint human-muscle-rig skeleton.
3. Treat the cranium and mandible as separate anatomical geometry islands with source transforms and an explicit mandibular pivot/hinge.
4. Any global coordinate registration must be one shared rigid transform applied to both meshes. Never independently fit/scale the cranium and mandible to a template.
5. Validate TMJ/condyle geometry and articulation independently from facial surface fitting. A visually close surface is not proof of correct joint mechanics.
6. Use Any Topology only as a candidate workflow for fitting the MetaHuman head shape to a reference head. Run it on a copy and evaluate Fit Report, landmarks, eye/mouth closure, joints and DNA output before considering adoption.
7. Bring muscle/tendon data in as an auxiliary anatomical layer with an explicit mapping table to existing bones. Do not auto-transfer skin weights between different hierarchies.

## Local safety adapter

`tools/anatomy/skull_pair_guard.py` validates the shared registration as a finite, right-handed rigid 4x4 transform (no scale, shear or reflection). It also validates both source object-world matrices as finite, affine and invertible while allowing distinct non-uniform object scales. It applies the same registration to both matrices and verifies that the mandible-in-cranium relative transform is unchanged.

Tests cover relative-transform preservation, different object scales, rejection of scale/shear/reflection, and rejection of singular, non-affine or non-finite source matrices. Result: **8 passed**.

## Geometry validation

The recovered original STL pair has closed manifold topology in the VTK checks: zero boundary and non-manifold edges on both meshes. VTK found no surface intersection curves at the configured tolerance. Bidirectional vertex-to-surface distances were evaluated, and a bidirectional point-in-closed-surface check found no vertices of either mesh inside the other. These are geometric screening results, not TMJ validation; units, orientation, local clearance and neutral jaw fit remain unresolved. See `SKULL_JAW_SOURCE_STL_COORDINATE_CHECK.md`.

## Not verified

- Blender scene opening/execution, source object matrices, and visual inspection.
- Verified STL unit convention, axis/handedness, anatomical left/right and condyle/fossa landmarks.
- Exact global triangle-to-triangle distance, local joint clearance, neutral occlusion and jaw articulation.
- Skin-weight transfer, facial runtime, or Unreal Engine 5.6 runtime.
- No source STL was edited or attached to the rig; no skin weights were transferred.

## Licence handling

Do not copy the MetaHuman for Blender add-on source into AutoMindAI without a separate GPL compatibility decision. Treat it as an external tool/workflow for now. Attribute human-muscle-rig's CC BY 4.0 data if any of that data is later reused; MIT code and CC BY data are separate. Review CraniumPy's Apache-2.0 notices and the provenance/licence of any bundled data before reuse.
