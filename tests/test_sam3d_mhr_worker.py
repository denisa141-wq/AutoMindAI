import base64
import importlib.util
import json
import math
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
WORKER_PATH = ROOT / "tools" / "sam3d_mhr_worker.py"
SPEC = importlib.util.spec_from_file_location("sam3d_mhr_worker", WORKER_PATH)
WORKER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(WORKER)


class Sam3DMhrWorkerContractTests(unittest.TestCase):
    def test_worker_is_resident_and_uses_official_estimator_expression_output(self):
        source = WORKER_PATH.read_text(encoding="utf-8")
        self.assertIn("from sam_3d_body import load_sam_3d_body, SAM3DBodyEstimator", source)
        self.assertIn('estimator.process_one_image(image, inference_type="body")', source)
        self.assertIn('"expr_params"', source)
        self.assertIn('"avatar.mhr.expression"', source)
        self.assertIn('"avatar.mhr.expression.cleared"', source)

    def test_metadata_rejects_bool_and_negative_ids(self):
        with self.assertRaises(ValueError):
            WORKER._validate_metadata({"frame_id": True, "timestamp_ms": 0})
        with self.assertRaises(ValueError):
            WORKER._validate_metadata({"frame_id": -1, "timestamp_ms": 0})
        with self.assertRaises(ValueError):
            WORKER._validate_metadata({"frame_id": 1, "timestamp_ms": -1})

    def test_extract_coefficients_preserves_signed_values(self):
        import numpy as np
        values = np.linspace(-0.75, 0.75, 72, dtype=np.float32)
        result = WORKER._extract_coefficients({"expr_params": values})
        self.assertEqual(len(result), 72)
        self.assertAlmostEqual(result[0], -0.75)
        self.assertAlmostEqual(result[-1], 0.75)

    def test_extract_coefficients_rejects_wrong_count_and_non_finite(self):
        import numpy as np
        with self.assertRaises(ValueError):
            WORKER._extract_coefficients({"expr_params": np.zeros(71)})
        values = np.zeros(72)
        values[4] = np.nan
        with self.assertRaises(ValueError):
            WORKER._extract_coefficients({"expr_params": values})

    def test_selects_largest_person_without_averaging(self):
        small = {"bbox": [0, 0, 10, 10], "expr_params": [0.1] * 72}
        large = {"bbox": [0, 0, 20, 20], "expr_params": [0.2] * 72}
        self.assertIs(WORKER._select_person([small, large]), large)

    def test_protocol_clears_when_tracking_is_lost(self):
        class FakeEstimator:
            def process_one_image(self, image, inference_type):
                return []
        with patch.object(WORKER, "_decode_frame", return_value=object()):
            result = WORKER._handle_frame(
                FakeEstimator(),
                {"frame_id": 7, "timestamp_ms": 120, "image_b64": "AA=="}
            )
        self.assertEqual(result["type"], "avatar.mhr.expression.cleared")
        self.assertEqual(result["tracking"], "lost")


if __name__ == "__main__":
    unittest.main()
