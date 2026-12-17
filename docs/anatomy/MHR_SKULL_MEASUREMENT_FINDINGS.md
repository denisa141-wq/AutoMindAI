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


## Follow-up audit: PR #262 latest calibration artifact

- PR head: `2a76dd730557760178d5c75c73003664a51e0101`
- Calibration workflow run: `49917152584` (completed successfully)
- Artifact: `17053418268`, generated `skull_mhr_calibration_report.json`
- Report status remains measurement-only; no attachment, parenting, binding, or transform calibration was created.
- The report explicitly records `jaw_pivot_validation = REVIEW_REQUIRED_MISMATCH` in both `visual_previews` and `attachment`, with the same measured distance `0.08539456874132156 m`.

### Authored source transforms versus MHR coordinates

The paired Open Anatomy import report records a passing source-to-Blender matrix round-trip for both meshes (maximum local and world matrix deltas below `6e-8`, against a `2e-5` tolerance). The source-authored GLB node transforms are:

| Mesh | Authored translation (glTF) | Authored uniform scale |
|---|---|---:|
| `skull` | `[-0.00095276, 1.53801900, -0.00684215]` | 0.0889747180 |
| `mandible` | `[-0.00107254, 1.45882928, 0.02870183]` | 0.0608848762 |

These transforms were faithfully imported; the matrix audit does not indicate a conversion defect. The two source nodes have different authored scales (ratio approximately 1.46136), which must be treated as source data rather than silently normalized. The current report therefore establishes a real cross-asset alignment mismatch, but does not yet establish whether its cause is source anatomy placement, source node scaling, MHR neutral pose/orientation, or an incompatible reference pairing.

The native MHR joint-head coordinates in the calibration scene are approximately:

- `c_head`: `[0, -0.03544828, 1.53698921]` m
- `c_jaw`: `[0, -0.05434176, 1.55498350]` m
- `c_neck`: `[0, -0.00682777, 1.44191086]` m

The mandible world bounds are approximately X [-0.06196, 0.05981], Y [-0.07110, 0.01370], Z [1.41089, 1.50677] m. This confirms that the native `c_jaw` marker is above the mandible reference bounds in the current scene. It does not justify moving the joint or selecting `c_neck` as a substitute.

### Decision and next gate

1. Keep the MHR-126 source rig and both source meshes unchanged.
2. Do not apply a guessed scale, translation, rotation, or joint offset. In particular, do not normalize the two authored GLB scales merely because they differ.
3. Obtain and inspect the pinned source GLB and the exact MHR FBX import settings in one disposable Blender scene. Verify the armature object matrix, FBX unit conversion, forward/up axes, and bone coordinate frame against the source FBX metadata.
4. Identify bilateral mandibular condyles and temporal articular surfaces from actual mesh geometry/reference views. Proximity to a joint name is not a substitute for these landmarks.
5. Keep neutral alignment, jaw articulation, Blender visual sign-off, facial runtime, and UE 5.6 validation pending until those checks pass.

This follow-up is documentation-only. It changes no mesh, transform, MHR bone, bind pose, skin weight, or facial runtime.
