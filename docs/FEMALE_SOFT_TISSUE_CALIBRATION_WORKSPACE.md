# Female soft-tissue calibration workspace

## Purpose

Prepare a Blender review scene from the official Meta MHR v1.0.1 LOD0 FBX and the AutoMindAI female soft-tissue anatomy registry. The workspace is a calibration aid, not a finished anatomy model.

## Run

```bash
blender --background --python-exit-code 1 \
  --python tools/build_female_soft_tissue_calibration_workspace.py -- \
  --fbx <official-MHR-assets>/lod0.fbx \
  --registry assets/female_soft_tissue_anatomy_v1.json \
  --out <output-directory>
```

## Outputs

- `female_soft_tissue_calibration_workspace.blend`: imported native MHR LOD0 and a dedicated collection of hidden, unplaced anatomy locators.
- `female_soft_tissue_calibration_template.json`: one record per structure with empty surface-calibration fields.
- `female_soft_tissue_calibration_report.json`: source hashes, MHR joint/mesh counts and safety assertions.

## Locator workflow

The `AUTOMINDAI_FEMALE_ANATOMY_CALIBRATION` collection contains one Empty per registry structure. Locators are hidden and have `calibration_status=UNPLACED`; their default world origin is not a landmark. In Blender, reveal only the locator being calibrated, position it against the native LOD0 surface using face snapping, and keep it separate from the source mesh. Do not mark a locator reviewed until its surface point, triangle/barycentric coordinates, coordinate frame, source, side and reviewer have been recorded in the JSON template.

## Safety gates

- The source MHR armature, bind transforms, mesh vertices, polygons, vertex groups and skin weights are snapshotted before and after scene setup. The script aborts if the snapshots differ.
- It requires exactly 126 native MHR joints and validates the attached mesh vertex groups against those joint names.
- It creates no anatomical mesh geometry, no guessed XYZ values, no skin weights and no runtime deformation.
- Geometry generation and binding remain blocked until the landmarks are calibrated and independently reviewed on the actual MHR LOD0 surface.
