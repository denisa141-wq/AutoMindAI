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
- Shared rigid transform guard added and hardened.
- Shared registration must be finite, affine, right-handed and rigid; scale/shear/reflection rejected.
- Source object transforms must be finite, affine and invertible; non-uniform object scales remain permitted.
- Tests: 8 passed, including invalid source matrix cases.

RECOVERED ORIGINAL GEOMETRY AND SCENE:
- Original SKULL_CRANIAL_MAXILLA.stl and SKULL_MANDIBLE.stl recovered and hash-verified; see SKULL_JAW_SOURCE_STL_COORDINATE_CHECK.md.
- Both cleaned STL surfaces have zero boundary and non-manifold edges in VTK checks.
- No intersection curves detected; bidirectional point-in-closed-surface check found no vertices of either mesh inside the other.
- The anatomy bundle contains skull_mhr_calibration.blend (125,968,812 bytes) and skull_mhr_calibration_report.json. The report describes MHR-126 and c_head/c_jaw rigid vertex-group bindings but leaves transforms, neutral alignment, jaw pivot and articulation pending.
- Blender itself was not installed; the .blend file was not opened or executed. The JSON report is not treated as a substitute for Blender visual validation.

NOT VERIFIED:
- Blender scene opening, source object matrices, STL units, axis/handedness, anatomical left/right and condyle/fossa landmarks.
- Exact global triangle-to-triangle distance, local joint clearance, neutral occlusion and jaw articulation.
- Skin-weight transfer, facial runtime or Unreal Engine 5.6 runtime.
- No external repository source was copied into AutoMindAI.
