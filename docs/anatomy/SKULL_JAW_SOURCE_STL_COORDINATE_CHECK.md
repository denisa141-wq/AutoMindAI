# Skull–mandible source STL coordinate check

**Status:** preliminary geometric check; not an anatomical or TMJ validation.

## Source assets

Both original binary STL files were recovered from the connected user Dropbox folder and inspected without modifying the source files.

| Asset | Binary size | Triangles | SHA-256 |
| --- | ---: | ---: | --- |
| `SKULL_CRANIAL_MAXILLA.stl` | 41,478,484 bytes | 829,568 | `45062e731484a25ce2811dc0a9dd54a7daf15af2a78d2e0573516b8d71d3d647` |
| `SKULL_MANDIBLE.stl` | 3,785,484 bytes | 75,708 | `97288a0372c82f3d88e417a31dbdf998265ca838924d7b5683e19bd7858e3bc4` |

Both files have exact binary STL length (84-byte header plus 50 bytes per triangle).

## Raw coordinate bounds

Coordinates below are reported exactly as stored in the STL files. Units, axis convention, handedness and origin are not encoded/confirmed by this check.

| Asset | X min..max | Y min..max | Z min..max |
| --- | --- | --- | --- |
| Cranium/maxilla | 166.4791..307.3735 | 126.4131..316.2377 | 1562.6532..1723.7094 |
| Mandible | 178.7821..298.7964 | 134.1450..224.0628 | 1515.3995..1596.6606 |

The coordinate ranges overlap in all three axes. This is evidence that the files may already share a useful coordinate frame, but bounding-box overlap alone does not establish registration.

## Preliminary bilateral surface-neighbour check

A deterministic surface-sampling comparison was run with trimesh 4.11.1 and SciPy cKDTree. The cranium surface was sampled at 800,000 points and the mandible at 500,000 points. Candidate condylar regions were selected by broad coordinate windows (left candidate X<205, right candidate X>275, with Y>190 and Z>1570). Nearest sampled surface-point distances from mandible to cranium were:

| Candidate side | Minimum sampled distance |
| --- | ---: |
| X<205 | 0.392 STL coordinate units |
| X>275 | 0.270 STL coordinate units |

A separate nearest-vertex comparison gave minima of approximately 0.461 and 0.288 coordinate units for the same candidate regions. These are approximate nearest-neighbour results, not exact triangle-to-triangle distances. The side labels are coordinate-side labels only; anatomical left/right has not been established from a verified orientation convention.

## Interpretation and limits

- The source meshes are close at two bilateral posterior/condylar candidate regions in their current stored coordinates. This is encouraging and differs from the old experimental rig diagnostic that measured the `c_jaw` bone-to-mandible gap; those measurements refer to different geometric objects and are not directly comparable.
- The reported distances do **not** prove correct condyle-to-fossa fit, joint clearance, absence of mesh penetration, or correct neutral occlusion.
- Exact surface distance and intersection testing were not available in this run because the triangle-proximity acceleration dependency (`rtree`) is absent. Sampling can miss small local extrema.
- The coordinate unit and anatomical orientation must be confirmed. No independent transforms were applied to either STL.
- No mesh was edited, re-meshed, scaled, aligned, attached to the rig, or had weights transferred.
- Blender scene validation, landmark-based registration, jaw articulation, facial runtime, and Unreal Engine 5.6 runtime were not run.

## Required next validation

1. Confirm STL units and axis/handedness/origin from the source/export workflow.
2. Identify anatomical landmarks on both condyles and the corresponding cranial fossae; verify left/right orientation.
3. Run exact triangle-surface distance and collision/intersection checks in the verified frame.
4. Review the neutral jaw position and articulation in Blender before any rig attachment.
5. Keep the existing MetaHuman 126-joint rig, skin weights, facial runtime, muscles and tendons unchanged until those checks pass.

The STL binaries are intentionally not committed to this repository; this report records hashes and derived diagnostics only.
