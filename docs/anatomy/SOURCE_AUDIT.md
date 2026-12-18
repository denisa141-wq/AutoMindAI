SOURCE AUDIT — 2026-12-18

MetaHumanForBlender:
- Supplied source licence: GPL-3.0-or-later.
- README says the add-on does not include MetaHuman characters, DNA files or textures; those remain under Epic's licence.
- Release 1.1.0 and docs/neutral-pose.md describe Any Topology: landmark-guided wrapping of the MetaHuman head to a head mesh of another topology; the MetaHuman head retains its own vertices/faces, rig and expressions.
- This is head-shape fitting, not skull/mandible STL registration or TMJ articulation solving.

CraniumPy:
- Supplied source licence: Apache-2.0.
- README describes rigid landmark registration using sellion and left/right tragus, with optional non-rigid template fitting as a separate stage.
- Not a TMJ-specific solver. Automated landmarking is not validated here for the user's skull/mandible pair.
- Clinical/sample data and templates require separate provenance/licence review.

human-muscle-rig:
- Supplied README states 261 structures (muscles, bones, tendons, fasciae) on 76 joints.
- Code licence MIT; anatomical data/model CC BY 4.0 with attribution. Keep these layers distinct.
- Not a replacement for AutoMindAI's target MetaHuman rig.

LOCAL PROTOTYPE:
- Shared rigid transform guard added.
- Tests use different example object scales 0.089 and 0.061, preserve relative transform, and reject scale/shear and reflection in the shared registration.
- Test result: 3 passed.
- Tests validate matrix invariants only; they are not anatomical validation.

RECOVERED ORIGINAL GEOMETRY:
- Original SKULL_CRANIAL_MAXILLA.stl and SKULL_MANDIBLE.stl were recovered from the connected Dropbox source and hash-verified; detailed hashes and mesh statistics are in SKULL_JAW_SOURCE_STL_COORDINATE_CHECK.md.
- VTK topology inspection found no boundary or non-manifold edges in either cleaned surface.
- VTK triangle-surface intersection check returned zero intersection curves at the configured tolerance. This does not establish correct TMJ fit or rule out containment, near-contact, or anatomical misregistration.

NOT VERIFIED:
- Source Blender scene, object world matrices, unit convention, axis/handedness and anatomical left/right orientation remain unconfirmed.
- Exact global triangle-to-triangle minimum distance, collision/containment, condyle-to-fossa landmarks, neutral occlusion and jaw articulation remain unverified.
- No skin-weight transfer, runtime rig validation, facial runtime test or Unreal Engine 5.6 runtime test was run.
- No external repository source was copied into AutoMindAI.
