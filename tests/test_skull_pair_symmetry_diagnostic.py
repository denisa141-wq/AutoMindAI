#!/usr/bin/env python3
"""Unit tests for STL bilateral symmetry candidate analysis."""
import importlib.util
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "audit_skull_pair_symmetry.py"
SPEC = importlib.util.spec_from_file_location("audit_skull_pair_symmetry", SCRIPT)
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class SkullPairSymmetryDiagnosticTests(unittest.TestCase):
    def test_detects_known_bilateral_axis_without_claiming_registration(self):
        import numpy as np

        rng = np.random.default_rng(20261217)
        right = np.column_stack((
            rng.uniform(0.2, 2.0, 800),
            rng.normal(0.4, 0.45, 800),
            rng.normal(-0.2, 0.7, 800),
        ))
        left = right.copy()
        left[:, 0] *= -1.0
        points = np.vstack((right, left))
        result = MODULE.analyze_symmetry(points)
        self.assertEqual(result["best_axis_candidate"], "X")
        self.assertGreater(result["best_to_second_error_ratio"], 1.5)
        self.assertLess(result["axis_scores"]["X"]["p90_nearest_reflection_error_raw_units"], 1e-6)

    def test_analysis_is_explicitly_non_destructive_and_unit_agnostic(self):
        import inspect

        source = inspect.getsource(MODULE)
        self.assertIn('"units": "UNKNOWN_RAW_SOURCE_UNITS"', source)
        self.assertIn('"transform_computed": False', source)
        self.assertIn('"transform_applied": False', source)
        self.assertIn('"source_geometry_modified": False', source)
        self.assertIn('"anatomical_landmarks_verified": False', source)
        self.assertIn('"joint_articulation_verified": False', source)


if __name__ == "__main__":
    unittest.main()
