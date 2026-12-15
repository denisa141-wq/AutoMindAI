# AutoMindAI skull reference layer

Status: extraction pipeline added; the generated binary asset is produced by CI and remains pending visual and Unreal Engine validation.

## Source and license

- Source: Open Anatomy 3D, pinned commit \`c050aa7b1bc56ceed668199b01ea017341928d7b\`.
- Model: female anatomy GLB, upstream size 8,134,732 bytes.
- Extracted catalog structures: \`skull\` and \`mandible\`.
- License: CC BY 4.0. Preserve the full upstream attribution and indicate modifications.
- The upstream model is for education and visualization, not diagnosis or clinical decisions.

Required attribution:
> Anatomy: BodyParts3D © The Database Center for Life Science (CC BY 4.0);
> female organs: Human Reference Atlas 3D Reference Organs, HuBMAP (CC BY 4.0);
> female body: MakeHuman (CC0). Modified by open-anatomy-3d
> (https://github.com/MervinR07/open-anatomy-3d), CC BY 4.0.

## Integration boundary

The skull and mandible are extracted as separate meshes into a standalone GLB anatomy-reference layer. They are not automatically attached to the live MHR rig. The 126-bone MHR source, hierarchy, transforms, bind pose, skin weights, facial curves, jaw controls and expression components must remain unchanged.

The mandible is retained separately so a later, separately reviewed adapter can align it with the existing jaw control. No guessed bone binding or skin-weight transfer is allowed.

## Validation gates

1. Download the pinned upstream asset and verify its expected byte size and source commit.
2. Decode the upstream \`EXT_meshopt_compression\` payload without lossy optimization.
3. Import into the pinned Blender version and locate both catalog structures by semantic node name.
4. Reject missing/empty meshes and non-finite vertex coordinates.
5. Export the selected skull and mandible as a separate GLB and record bounds, topology counts and SHA-256.
6. Inspect front, side, rear and three-quarter views for missing cranial regions, holes, normals and scale.
7. Import the generated GLB into Unreal Engine 5.6 as a separate reference asset.
8. Only after visual approval, build a disposable jaw alignment test. Do not bind it to production MHR until transform and deformation checks pass.

A successful extraction CI is not production acceptance. The final asset remains pending visual inspection and UE 5.6 validation.

## Disconnected-component forensics

The Blender audit now records every edge-connected face island separately for both skull and mandible. Connectivity is based on shared geometric edges with quantized world-space endpoints (1e-6 tolerance), not Blender vertex indices. This avoids treating glTF's duplicated vertex records at UV/normal/material seams as real anatomical gaps. The tolerance is used only for diagnostics; no vertices are welded or moved. Surface areas and zero-area face checks are computed from transformed world-space triangle coordinates, so non-uniform object scale does not distort the reported measurements. Each island receives a stable report-local component ID and includes face count, vertex count, surface area calculated after the object world transform (world units), world-space bounds, centroid, and a descriptive size class (tiny, small, medium, large). The report includes aggregate counts by size class.

These fields are diagnostic only. A small island is not automatically classified as scan noise or removed: anatomical fragments, thin structures, and source segmentation artifacts require visual review against the source anatomy. No vertex welding, component deletion, remeshing, hole filling, smoothing, or normal changes are performed by this audit. The original source and MHR rig remain unchanged.


## Conservative degenerate-face cleanup

The derived reference export removes only faces whose triangulated world-space area is at or below 1e-15 world units. This targets collapsed faces with coincident vertices and no surface area. It does not weld or move vertices, fill holes, remesh, smooth, recalculate normals, or modify the pinned upstream source file. The report records the number of duplicate faces and zero-area faces removed separately. Tiny disconnected components are retained for anatomical review.

## Latest MHR calibration evidence — 2026-12-15

The successful Blender 4.2.23 calibration-scene workflow confirms the MHR source remains unchanged:
- 126 joints; joint signature, skin-weight signature and body-mesh geometry signature match the audit report.
- The cranium and mandible remain separate non-empty mesh objects and are rigidly bound to `c_head` and `c_jaw` respectively.
- No mesh welding or skin-weight transfer was performed.

The current pose is **not accepted**. The report measures an 85.4 mm nearest-surface distance from the `c_jaw` joint origin to the mandible and a 48.2 mm distance to its world AABB. These are proximity diagnostics, not anatomical landmark measurements. The preview visibly shows the mandible in a markedly open position. Do not treat this as a calibrated neutral bite or a verified TMJ pivot.

Before accepting the jaw:
1. identify left and right mandibular condyle centres and corresponding temporal mandibular fossae;
2. determine the hinge/translation path and neutral occlusion from an anatomically aligned source;
3. compare upper and lower dental arcades;
4. create a disposable jaw-pivot test without changing MHR-126;
5. render front, rear, left, right, top and bottom views;
6. validate jaw opening/closing in Blender and Unreal Engine 5.6.

The skull object contains 40 edge-connected components, not 40 proven individual bones. The current Open Anatomy source provides one fused cranium object plus a separate mandible. It does not satisfy the requirement for 22 separately identified cranial/facial bones. The 6 components with fewer than 10 faces and 14 small components are retained for review; they are not automatically deleted or assigned bone identities.

Artifact evidence: workflow run #29, artifact `automindai-skull-mhr-calibration-scene`. This is an audit scene, not a production-approved skull.
