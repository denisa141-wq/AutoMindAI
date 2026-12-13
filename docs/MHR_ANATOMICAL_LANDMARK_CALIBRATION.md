# AutoMindAI — MHR anatomical landmark calibration stage

This isolated stage extracts paired anatomical landmark coordinates from the existing MHR/legacy rest-transform audit report.

## Run

```bash
python tools/build_mhr_anatomical_landmark_calibration.py \
  --comparison mhr_rest_transform_comparison.json \
  --json mhr_anatomical_landmark_calibration.json \
  --csv mhr_anatomical_landmark_calibration.csv
python -m unittest discover -s tests -v
```

## Safety

- MHR 126-bone rig remains primary.
- The 66-bone rig is comparison-only.
- Coordinates remain in separate normalized frames; they must not be overlaid as world-space positions.
- No scale, transform, armature, mesh, bind matrix, or skin-weight changes are applied.
- The output is a manual calibration reference, not a production retarget solution.
