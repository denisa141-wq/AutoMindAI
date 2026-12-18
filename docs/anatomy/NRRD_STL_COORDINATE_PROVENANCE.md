# NRRD ↔ STL coordinate provenance gate

## Purpose

This is a fail-closed preflight for the Visible Human Female skull source pair. It records
the spatial fields present in the source NRRD header and the bounds/hash of each STL.
It deliberately does not guess units, RAS/LPS, handedness, origin, or a registration.

## Source pipeline currently documented

BoneHub states that the source DICOM was converted to NIfTI, segmentations were made
from aligned whole-body CT, and surface models were exported in 3D Slicer with smoothing
factor 0.5. The published mesh README shows `ExportAllSegmentsToModels`; it does not
record the STL coordinate-frame setting or a post-export transform. The meshes were
subsequently cleaned in Rhino3D. Therefore the NRRD header alone cannot prove the
coordinate frame of an already-cleaned STL.

## Run

```bash
python tools/audit_nrrd_stl_coordinate_provenance.py \
  --nrrd path/to/SKULL.seg.nrrd \
  --stl path/to/SKULL_CRANIAL_MAXILLA.stl \
  --output skull-cranium-coordinate-audit.json
```

The default result is intentionally blocked until the STL coordinate frame and unit
are supplied as explicit evidence-backed arguments. Supplying those labels only records
the evidence; it does not authorize calibration. The NRRD spatial fields must also be
present, and a separate geometric cross-check against the segmentation/CT is still
required before a transform can be approved.

## Safety invariants

- No input file is modified.
- No guessed 0.001 scale, axis swap, reflection, or translation is applied.
- MHR-126 rest pose, hierarchy, body geometry, and skin weights are outside this tool.
- UE 5.6 Editor runtime is recorded as `SKIPPED_BY_USER`, not passed.
- A successful metadata read is not an anatomical or clinical validation.
