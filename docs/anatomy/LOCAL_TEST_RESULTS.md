Local prototype test run:
`python -m pytest -q -p no:cacheprovider tests/anatomy`

Result: **8 passed**.

Coverage:
- Shared rigid transform preserves mandible-in-cranium relative transform.
- Distinct uniform and non-uniform example object scales remain unchanged.
- Scale and shear in the shared registration are rejected.
- Reflection in the shared registration is rejected.
- Singular, non-affine and non-finite object-world matrices are rejected.
- A singular source object matrix is rejected before registration.

Not run:
- Blender runtime integration. The recovered `skull_mhr_calibration.blend` scene is 125,968,812 bytes, but Blender is not installed in the execution environment.
- Actual STL-to-MHR scene registration, neutral TMJ fit or jaw articulation.
- Full upstream project test suites.
