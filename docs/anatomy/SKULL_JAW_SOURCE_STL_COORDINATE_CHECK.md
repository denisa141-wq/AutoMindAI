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
2. VTK 9.6.2 `vtkStaticCellLocator` queried every mandible vertex against the cranium triangle surface and every cranium vertex against the mandible triangle surface. The two directional minima were:
   - Mandible vertices → cranium surface: 0.379 at X<205 and 0.225 at X>275.
   - Cranium vertices → mandible surface: 0.391 at X<205 and 0.233 at X>275.

The directional minima are vertex-to-triangle nearest distances, not a mathematically complete global triangle-to-triangle minimum: closest points can lie in the interiors of two edges. The values nevertheless provide a two-way vertex-surface proximity check.

## Surface topology, intersection and containment checks

The two STL files were loaded with VTK 9.6.2, cleaned and triangulated without changing the source files.

| Check | Cranium/maxilla | Mandible |
| --- | ---: | ---: |
| Triangle cells | 829,568 | 75,708 |
| Boundary edges | 0 | 0 |
| Non-manifold edges | 0 | 0 |

`vtkIntersectionPolyDataFilter` returned status 1 and zero intersection curves/points at tolerance 1e-8 in the STL coordinate frame.

A bidirectional point-in-closed-surface check using `vtkSelectEnclosedPoints` classified:
- Mandible vertices inside cranium: 0 / 37,820.
- Cranium vertices inside mandible: 0 / 414,740.

Together, the clean closed-surface topology, no detected surface intersection curves, and zero inside vertices in either direction provide evidence against surface crossing or whole-mesh containment in this coordinate frame. They do not prove anatomically correct condyle-to-fossa fit, local clearance, neutral occlusion, or jaw mechanics. The intersection and point-in-surface algorithms also have numerical tolerances and do not replace visual landmark review.

## Recovered MHR calibration scene and report

The anatomy bundle contains `skull_mhr_calibration.blend` (125,968,812 bytes) and `skull_mhr_calibration_report.json`. The report identifies Blender 4.2.23 LTS, the 126-joint `body_world` armature, a cranium target of `c_head`, and a mandible target of `c_jaw`. It reports:
- `transforms_calibrated=false`, `objects_parented=false`, and `objects_joined=true`.
- Separate cranium and mandible disconnected geometry islands and separate `c_head`/`c_jaw` vertex groups on one mesh object.
- MHR rig, body weights and source mesh transforms preserved during that import.
- `neutral_alignment=PENDING_REVIEW`, `jaw_articulation=PENDING`, `jaw_pivot_validation=PENDING_REVIEW`, `blender_visual_review=PENDING`, and `ue56_runtime=PENDING`.
- Diagnostic `c_jaw`-to-mandible nearest surface distance 0.0853946 m. This is a joint-marker-to-mesh proximity metric, not a condyle-to-fossa measurement.

The scene binary was recovered but not opened or executed in this environment because Blender is not installed. Its JSON report is evidence of the prior scene-generation audit, not a substitute for opening and validating the scene.

## Interpretation and limits

- The original STL pair is close at two posterior/condylar candidate regions in its stored coordinate frame. Coordinate-side labels are not confirmed anatomical left/right.
- Bidirectional vertex-to-surface measurements, closed topology, no detected intersection curves, and no sampled vertices inside the opposing closed mesh are useful geometric evidence, but do not establish TMJ anatomy or function.
- STL units, axis convention, handedness, origin and anatomical orientation must be confirmed from the export workflow.
- No mesh was edited, re-meshed, scaled, aligned, attached to the rig, or had weights transferred.
- Blender scene validation, landmark-based registration, neutral-jaw fit, jaw articulation, facial runtime, and Unreal Engine 5.6 runtime were not run.

## Required next validation

1. Open the recovered `.blend` scene in Blender 4.2.23 LTS or a verified compatible version; compare actual object matrices with the JSON report.
2. Confirm STL units and axis/handedness/origin from the source/export workflow.
3. Identify bilateral condylar and cranial-fossa landmarks; verify anatomical left/right.
4. Perform local condyle-to-fossa clearance and contact analysis in the verified frame.
5. Review neutral occlusion and jaw articulation in Blender before any rig attachment or transform calibration.
6. Keep the existing MetaHuman 126-joint rig, skin weights, facial runtime, muscles and tendons unchanged until those checks pass.

The STL binaries are intentionally not committed to this repository; this report records hashes and derived diagnostics only.
