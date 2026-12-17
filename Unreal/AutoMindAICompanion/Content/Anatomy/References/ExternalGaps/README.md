# External anatomy gap reference assets (UE 5.6)

This folder is the destination for the separately generated FBX reference assets from the GitHub Actions artifact automindai-external-anatomy-gap-assets.

## Import procedure

1. Download the successful workflow artifact automindai-external-anatomy-gap-assets.
2. Keep anatomy-coverage-report.json and all source notices with the FBX files.
3. Import each FBX as Static Meshes.
4. Disable Combine Meshes, Skeletal Mesh, skeleton assignment, animation import and automatic collision generation.
5. Keep each donor source in a separate subfolder/collection:
   - BodyExplorer alternate anatomy structures
   - BodyExplorer optional sesamoid variants
   - Human Muscle Rig alternative connective tissue
   - Open Anatomy 3D female reference
6. Do not merge any donor geometry into the MHR avatar mesh.

## Expected assets

- bodyexplorer-alternative-missing-structures.fbx — structures absent from Écorché by FMA/name comparison.
- bodyexplorer-optional-sesamoid-variants.fbx — left/right foot sesamoid variants only. Hyoid is already supplied by the canonical 206-bone Z-Anatomy supplement and is deliberately not duplicated here.
- human-muscle-rig-alternative-connective.fbx — uncovered connective-layer structures such as the patellar ligament.
- open-anatomy-female-reference.fbx — female skin, skeleton, grouped muscles, organs, vessels, nerves, breasts, reproductive organs and pelvic-floor reference geometry.
- anatomy-coverage-report.json — exact extraction list, source identifiers and output hashes.

## Coordinate and scale handling

The BodyExplorer source is BodyParts3D-based: X left/right, Y front/back, Z bottom/top, millimetres. Its importer applies the published axis conversion to a Y-up scene and converts mm to cm for Unreal. This geometry is centred using the BodyExplorer anatomy bounds and must still be visually checked against the AutoMindAI reference frame.

Open Anatomy 3D female and Human Muscle Rig use metres. Their exported reference meshes are converted to centimetres. Keep all donor models separate until UE 5.6 scale, orientation and alignment checks pass.

## Source priority and duplicate control

The primary supplement for the standard 206-bone inventory and missing muscles/connective tissues is the Z-Anatomy package from the separate workflow anatomy-source-comparison.yml. It includes the ten missing adult-bone instances identified in assets/anatomical_skeleton_206_inventory_v1.json. BodyExplorer and Human Muscle Rig FBX outputs are alternate geometry references; compare the source report before importing them alongside Z-Anatomy, and do not place duplicate structures from two donors into the same production level. The two foot sesamoids are optional variants, not part of the standard 206 count.

## Non-destructive boundary

- MHR-126 remains the only live avatar animation rig.
- The donor 76-joint Human Muscle Rig is not imported as a replacement skeleton.
- No skin weights, MHR bone bindings, Control Rig constraints or runtime deformation are created.
- No facial DNA, RigLogic, AvatarFaceAnimationComponent or FaceCurveDriverComponent assets are modified.
- All source names and provenance metadata are retained.
- Keep the original upstream attribution and license notices alongside the derived FBX assets.

## Important coverage limitations

The Open Anatomy 3D female model contains combined breast meshes and combined pelvic-floor geometry. It does not provide independent meshes for mammary lobes/lobules/ducts, Cooper ligaments, vulvar substructures, clitoris, endopelvic fascia, perineal membrane or individual uterine supporting ligaments. The source mapping file records these as unavailable rather than inventing geometry.

The imported models are educational reference assets, not clinical or diagnostic models.
