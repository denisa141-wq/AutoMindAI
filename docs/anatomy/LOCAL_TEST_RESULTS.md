Local prototype test run:
python -m pytest -q -p no:cacheprovider tests/anatomy

Result: 3 passed

Coverage:
- Shared rigid transform preserves mandible-in-cranium relative transform.
- Distinct example object scales (0.089 and 0.061) remain unchanged.
- Scale/shear registration rejected.
- Reflection rejected.

Not run:
- Blender runtime integration (requires Blender and user-owned MetaHuman DNA/assets).
- Actual AutoMindAI STL alignment or TMJ/condyle validation (source meshes/scene were not supplied).
- Full upstream project test suites.
