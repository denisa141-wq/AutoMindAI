# Skull and mandible registration decision

Status: diagnostic enhancement implemented; anatomical registration remains blocked pending reviewed landmarks.

## What the next Blender report records

The MHR calibration scene now records, separately for the cranium and mandible:

- object local scale and evaluated world scale;
- local and world AABB dimensions;
- world AABB centre and longest world-AABB extent axis;
- distance from the intended native MHR joint head to the world AABB centre;
- complete object world and basis matrices;
- the existing point-to-AABB and evaluated-mesh nearest-surface measurements.

The longest AABB axis is descriptive only. It is not a determination of anatomical orientation. An object scale of 1.0 does not prove that source transforms were baked into mesh vertices. STL does not encode units, handedness, or axis orientation.

## Interpreting the existing 85.39 mm value

The existing 85.39 mm value is the Euclidean nearest-surface distance from native MHR `c_jaw` joint-head position to the evaluated mandible surface in the imported Open Anatomy GLB calibration scene. It is not a bounds-centre distance. The new report adds the centre distance as a separate field; neither measurement is an anatomical pivot or a corrective offset.

The user-supplied STL pair is a different source asset from the Open Anatomy GLB used by the current calibration workflow. Its coordinate frame and provenance remain unknown and must not be conflated with the GLB measurements.

## Source STL geometry result

The exact Dropbox source files were recovered and their SHA-256 values and binary triangle counts independently matched `assets/skull_reference_stl_audit.v1.json`. A deterministic sampled reflection-neighbour analysis was run across X/Y/Z for both meshes. X is the strongest bilateral symmetry-axis candidate for both meshes:

- Cranium candidate midline: X = 237.9213 raw units; p90 reflection-neighbour error = 3.7670 raw units.
- Mandible candidate midline: X = 237.5983 raw units; p90 reflection-neighbour error = 4.8073 raw units.
- Difference between candidate planes: 0.3229 raw units, approximately 0.269% of the smaller X extent.

This is evidence that the two STL meshes are geometrically consistent around a common candidate left/right axis. It does not establish millimetres, axis sign, anterior/posterior direction, handedness, source origin, or the true condylar hinge. The candidate must be checked against visible anatomical landmarks before any transform is approved. Full machine-readable values: `assets/skull_reference_symmetry_diagnostic.v1.json`.

## Registration gate

Registration is limited to a rigid transform with no scale. It must be solved from reviewed, homologous anatomical landmark pairs, with at least three non-collinear correspondences and preferably six or more distributed landmarks. The required review includes nasion, bregma, basion, bilateral mandibular condyles, and bilateral temporal articular surfaces. A numerical fit must report per-landmark residuals and aggregate RMS/max error before a reviewer can accept it.

No transform is computed or applied by this diagnostic change. No source geometry, MHR-126 joint, hierarchy, rest pose, bind pose, skin weight, facial curve, or runtime component is modified. No jaw pivot is inferred from `c_jaw`, `c_neck`, a centroid, an AABB axis, or a guessed 1–4 mm gap.

## Validation scope status

- Static source-contract checks: added to GitHub CI; result pending for the current PR head.
- Blender 4.2.23 measurement scene: CI workflow pending; user STL staging requires the exact two local STL files and official MHR FBX.
- Unreal Engine 5.6 Editor/runtime: `SKIPPED_BY_USER` for this work cycle; it is excluded from the requested acceptance scope and is **not** represented as a successful UE validation.
- MHR-126 source rig, bind pose, weights and facial runtime: protected by existing invariants; no edits were made by this change.

## Acceptance sequence

1. Run the pinned GLB + MHR FBX calibration workflow and inspect the new centre/scale/AABB diagnostics.
2. Separately stage the supplied STL pair and establish its source units, axes, handedness, and exact provenance.
3. Identify and review bilateral condyle and temporal articular-surface landmarks on the same source pair.
4. Fit a rigid, no-scale transform on a disposable scene; inspect residuals and neutral-pose alignment.
5. Verify the bilateral hinge axis and jaw opening/closing without modifying the MHR source rig.
6. Only after visual review, approve any derived attachment and test the facial runtime. UE 5.6 remains a separate validation gate.

A passing structural report or CI test does not constitute Blender visual sign-off or UE 5.6 runtime validation.
