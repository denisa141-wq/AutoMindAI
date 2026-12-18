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

## Bilateral condylar-candidate proximity

Candidate condylar regions were selected by broad coordinate windows: X<205 and X>275, with Y>190 and Z>1570. The side labels are coordinate-side labels only; anatomical left/right has not been established from a verified orientation convention.

Two independent nearest-neighbour checks were performed:

1. Dense surface sampling (trimesh 4.11.1 / SciPy cKDTree): 800,000 cranium surface samples and 500,000 mandible samples. Minimum sampled distances were 0.392 (X<205) and 0.270 (X>275) STL coordinate units.
2. Vertex-to-triangle distance (VTK 9.6.1 `vtkDistancePolyDataFilter`): queried every mandible mesh vertex against the triangulated cranial surface. This gives exact nearest-point distances from each mandible vertex to the cranium triangles, but it does not calculate the exact global minimum between arbitrary triangle interiors.

| Candidate side | Minimum mandible-vertex to cranium-triangle distance | 1st percentile | 5th percentile |
| --- | ---: | ---: | ---: |
| X<205 | 0.379 | 0.958 | 2.002 |
| X>275 | 0.225 | 0.687 | 1.472 |

The minima occur near the posterior/condylar candidate areas. The result supports that the source meshes are already close in their stored coordinates at both candidate regions.

## Surface topology and intersection check

The two STL files were loaded with VTK 9.6.1, cleaned and triangulated without changing the source files.

| Check | Cranium/maxilla | Mandible |
| --- | ---: | ---: |
| Triangle cells | 829,568 | 75,708 |
| Boundary edges | 0 | 0 |
| Non-manifold edges | 0 | 0 |

`vtkIntersectionPolyDataFilter` was run on the two cleaned triangle surfaces. It returned status 1 and zero intersection curves/points, with VTK reporting no intersection at the configured tolerance (1e-8 in the STL coordinate frame).

This is evidence that the algorithm did not find crossing/intersection curves between the two triangle surfaces. It is **not** a complete collision/containment proof: closed surfaces can be nested without crossing, and the result does not establish joint clearance, anatomical fit, or correct neutral occlusion. A full containment review and exact global triangle-to-triangle distance remain outstanding. A subsequent bidirectional VTK distance-filter run exceeded the execution time limit, so no new bidirectional distance result is claimed.

## Interpretation and limits

- The source meshes are close at two bilateral posterior/condylar candidate regions in their current stored coordinates. This differs from the old experimental rig diagnostic that measured the `c_jaw` bone-to-mandible gap; those measurements refer to different geometric objects and are not directly comparable.
- The reported nearest-point distances do **not** prove correct condyle-to-fossa fit, joint clearance, absence of mesh penetration, or correct neutral occlusion. The true global triangle-to-triangle minimum can be smaller than the minimum queried vertex-to-surface distance.
- The surface intersection filter found no crossing curves, but does not rule out containment or anatomical misregistration.
- The coordinate unit and anatomical orientation must be confirmed. No independent transforms were applied to either STL.
- No mesh was edited, re-meshed, scaled, aligned, attached to the rig, or had weights transferred.
- Blender scene validation, landmark-based registration, jaw articulation, facial runtime, and Unreal Engine 5.6 runtime were not run.

## Required next validation

1. Confirm STL units and axis/handedness/origin from the source/export workflow.
2. Identify anatomical landmarks on both condyles and the corresponding cranial fossae; verify left/right orientation.
3. Complete bidirectional exact global surface-distance and collision/containment checks in the verified frame.
4. Review the neutral jaw position and articulation in Blender before any rig attachment.
5. Keep the existing MetaHuman 126-joint rig, skin weights, facial runtime, muscles and tendons unchanged until those checks pass.

The STL binaries are intentionally not committed to this repository; this report records hashes and derived diagnostics only.
