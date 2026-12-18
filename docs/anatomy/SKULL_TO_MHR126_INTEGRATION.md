# User STL skull-to-MHR-126 integration

Status: source pair identified and checksummed; production attachment is blocked pending calibration. This document supersedes Open Anatomy as the selected source for the intended skull integration. The Open Anatomy audit remains historical evidence only and must not be used to position these STL files.

## Selected source

Use only the two user-supplied binary STL files:

| Role | File | SHA-256 | Triangles |
|---|---|---|---:|
| Cranium / maxilla | `SKULL_CRANIAL_MAXILLA.stl` | `45062e731484a25ce2811dc0a9dd54a7daf15af2a78d2e0573516b8d71d3d647` | 829,568 |
| Mandible | `SKULL_MANDIBLE.stl` | `97288a0372c82f3d88e417a31dbdf998265ca838924d7b5683e19bd7858e3bc4` | 75,708 |

Both files identify as Rhino binary STL dated Nov 10 2025. STL does not encode units, up axis, forward axis, handedness or origin. The measured dimensions may be consistent with millimetres, but this remains unverified. Do not silently interpret them as millimetres or rescale.

The source meshes passed the recorded boundary-edge and non-manifold-edge checks. This does not establish anatomical correctness, occlusion, TMJ clearance or compatibility with the MHR neutral pose.

## Target and protected invariants

- Canonical target: Meta MHR v1.0.1 LOD0, exactly 126 native joints.
- Cranium target: `c_head`.
- Mandible target: `c_jaw`, as a separate articulated object.
- Preserve the existing MHR hierarchy, transforms, bind pose, mesh geometry and skin weights.
- Do not weld the cranium and mandible.
- Do not transfer skin weights from either STL.
- Preserve existing facial animation and expression runtime.
- The previous Open Anatomy GLB and its measured 85.39 mm `c_jaw` mismatch are not measurements of these STL files.

## Calibration gate — not yet passed

Before creating attachment transforms, import both STLs and the canonical MHR FBX into one disposable, version-pinned Blender scene. Establish and record:

1. Authoritative STL units, preferably from the originating Rhino document or a known physical reference dimension.
2. Source and target up/forward axes, handedness, origin and import conversion.
3. MHR neutral/rest pose and world transforms for `c_head` and `c_jaw`.
4. Reviewed cranial landmarks and bilateral mandibular condyles / temporal articular surfaces.
5. Neutral occlusion/alignment and jaw hinge axis.
6. Jaw-open motion clearance without cranium drift or mesh fusion.

No guessed scale, translation, rotation, joint offset or pivot is permitted. If source units or anatomical landmarks cannot be verified, keep the meshes as unbound reference objects and report the blocker.

## Attachment design after calibration

- Cranium remains a separate mesh and receives a calibrated rigid attachment to `c_head`.
- Mandible remains a separate mesh and receives a separately calibrated rigid attachment to `c_jaw`.
- No mesh joining, welding, remeshing, automatic weight transfer or changes to native MHR joints.
- Validate neutral, small-open and wide-open jaw poses in Blender before considering the attachment production-ready.

## Runtime scope

Unreal Engine 5.6 Editor/runtime validation is explicitly `SKIPPED_BY_USER` and must not be reported as passed. Other static validation and CI checks may proceed independently. Blender visual review remains pending until an actual scene is opened and reviewed.
