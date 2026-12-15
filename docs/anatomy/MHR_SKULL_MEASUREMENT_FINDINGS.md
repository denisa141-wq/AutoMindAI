# MHR-126 / skull measurement findings

Status: diagnostic evidence only. No anatomical attachment or pivot is approved.

## Provenance

- Repository revision: `04a73da45a35cf9457b20b9e9b958e4a74a0a101`
- Workflow: Skull and MHR calibration scene audit, run `49644777033`
- Artifact: `16931140296`, `skull_mhr_calibration_report.json`
- Blender: 4.2.23 LTS
- Source MHR: official Meta MHR v1.0.1 LOD0 FBX
- MHR joint count: 126
- Cranium and mandible are separate source-derived mesh objects.
- All distances below are Euclidean nearest-surface distances from the native joint head point to the evaluated mesh surface, in metres converted to millimetres for readability.

## Native target measurements

| Native joint | Parent | To cranium | To mandible |
|---|---|---:|---:|
| `c_head` | `c_neck` | 3.90 mm | — |
| `c_jaw` | `c_head` | — | 85.39 mm |

The `c_head` proximity is compatible with continuing a cranium alignment review, but it does not by itself establish a calibrated attachment transform.

The `c_jaw` point is not close to the mandible surface in this imported neutral scene. Its measured distance is a hard review warning, not a value from which to derive a corrective offset.

## Neighboring native joint diagnostics

| Joint | Parent | To cranium | To mandible |
|---|---|---:|---:|
| `c_neck` | `c_spine3` | 39.30 mm | 16.72 mm |
| `c_teeth` | `c_jaw` | 0.98 mm | 88.26 mm |
| `c_jaw_null` | `c_jaw` | 51.51 mm | 94.11 mm |
| `c_head_null` | `c_head` | 117.40 mm | 229.54 mm |
| `c_tongue0` | `c_jaw` | 8.79 mm | 78.91 mm |
| `c_tongue1` | `c_tongue0` | 4.38 mm | 85.87 mm |
| `c_tongue2` | `c_tongue1` | 9.71 mm | 100.71 mm |
| `c_tongue3` | `c_tongue2` | 27.32 mm | 109.63 mm |
| `c_tongue4` | `c_tongue3` | 36.23 mm | 113.57 mm |

These are proximity-only observations. In particular, the numerically nearest candidate to the mandible is `c_neck`, which is not an acceptable anatomical jaw-hinge substitute. Names, parent chains, and nearest-surface distance do not establish condylar anatomy or a joint pivot. No candidate is promoted to an attachment target.

## Visual review observations

The artifact's left-side preview shows a visible separation between the orange mandible reference mesh and the cranium. The native `c_jaw` marker is not located at a verified mandibular condyle/temporomandibular hinge landmark. This supports the existing pending neutral-alignment and jaw-articulation gates; it does not authorize manually moving the mandible.

The render is an isolated anatomy diagnostic with the MHR body mesh hidden for visibility. It is not a full-body fit validation.

## Required next evidence

1. Confirm source coordinate axes and anatomical orientation against the pinned source scene, not from centroid or color assumptions.
2. Identify left and right mandibular condyles and the corresponding temporal-fossa/articular landmarks on the source geometry, with reference views and provenance.
3. Record the bilateral hinge axis and a reviewed neutral mandibular pose in a disposable calibration copy.
4. Determine whether the source skull and mandible geometry can be registered to the canonical MHR neutral pose without altering the MHR rig, its bind pose, weights, or source geometry.
5. Test jaw opening only in a disposable derived scene after the hinge landmarks are reviewed.
6. Run actual Blender visual review and UE 5.6 editor/runtime validation.

## Protected invariants

- Keep the official MHR-126 joint names, hierarchy, rest pose, weights, and mesh geometry unchanged.
- Keep cranium and mandible as separate objects.
- Do not parent, weld, remesh, move, smooth, fill, or reweight source meshes based on these measurements.
- Do not use `c_neck`, `c_teeth`, `c_jaw_null`, or tongue joints as a guessed jaw pivot.
- Keep the 40 skull connected components unclassified until evidence-backed anatomical review is complete.
- Preserve the existing facial-expression runtime and its components.

Conclusion: the current pipeline has produced a reproducible measurement scene and identified a significant mandibular alignment issue. It has not produced a safe attachment transform. Neutral alignment, jaw articulation, facial runtime, visual review, and UE 5.6 remain pending.
