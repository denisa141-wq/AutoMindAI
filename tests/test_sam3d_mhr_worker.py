import importlib.util
import io
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
WORKER_PATH = ROOT / "tools" / "sam3d_mhr_worker.py"
SPEC = importlib.util.spec_from_file_location("sam3d_mhr_worker", WORKER_PATH)
WORKER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(WORKER)


class Sam3DMhrWorkerContractTests(unittest.TestCase):
    def test_worker_uses_upstream_api_and_native_expression_output(self):
        source = WORKER_PATH.read_text(encoding="utf-8")
        self.assertIn("from sam_3d_body import load_sam_3d_body, SAM3DBodyEstimator", source)
        self.assertIn('inference_type="body"', source)
        self.assertIn('"expr_params"', source)
        self.assertIn('"avatar.mhr.expression"', source)
        self.assertIn('"avatar.mhr.expression.cleared"', source)

    def test_metadata_rejects_bool_and_negative_ids(self):
        for request in (
            {"frame_id": True, "timestamp_ms": 0},
            {"frame_id": -1, "timestamp_ms": 0},
            {"frame_id": 1, "timestamp_ms": -1},
        ):
            with self.subTest(request=request), self.assertRaises(ValueError):
                WORKER._validate_metadata(request)

    def test_bbox_validation_accepts_valid_crop_and_rejects_invalid_values(self):
        import numpy as np
        result = WORKER._validate_bbox([10, 20, 90, 100], 100, 120)
        np.testing.assert_allclose(result, np.asarray([[10, 20, 90, 100]], dtype=np.float32))
        for bbox in ([0, 0, 0, 10], [-1, 0, 10, 10], [0, 0, 101, 10],
                     [0, 0, float("nan"), 10], [1, 2, 3], "0,0,10,10"):
            with self.subTest(bbox=bbox), self.assertRaises(ValueError):
                WORKER._validate_bbox(bbox, 100, 120)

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

    def test_selects_largest_valid_person_without_averaging(self):
        small = {"bbox": [0, 0, 10, 10], "expr_params": [0.1] * 72}
        large = {"bbox": [0, 0, 20, 20], "expr_params": [0.2] * 72}
        invalid = {"bbox": [0, 0, float("nan"), 2], "expr_params": [0.3] * 72}
        self.assertIs(WORKER._select_person([small, large, invalid]), large)
        self.assertIsNone(WORKER._select_person([{"bbox": [0, 0, 2, 2]}]))

    def test_protocol_clears_when_tracking_is_lost(self):
        class FakeEstimator:
            def process_one_image(self, image, bboxes, inference_type):
                return []
        with patch.object(WORKER, "_decode_frame", return_value=type(
            "Frame", (), {"shape": (120, 100, 3)})()):
            result = WORKER._handle_frame(
                FakeEstimator(),
                {"frame_id": 7, "timestamp_ms": 120, "image_b64": "AA=="}
            )
        self.assertEqual(result["type"], "avatar.mhr.expression.cleared")
        self.assertEqual(result["tracking"], "lost")

    def test_model_stdout_is_redirected_away_from_json_protocol(self):
        source = WORKER_PATH.read_text(encoding="utf-8")
        self.assertIn("contextlib.redirect_stdout(sys.stderr)", source)

    def test_bounded_reader_rejects_oversized_line_and_keeps_next_request(self):
        stream = io.BytesIO(b"x" * (WORKER.MAX_LINE_BYTES + 10) + b"\n{}\n")
        raw, too_large = WORKER._read_bounded_line(stream)
        self.assertIsNone(raw)
        self.assertTrue(too_large)
        raw, too_large = WORKER._read_bounded_line(stream)
        self.assertEqual(raw, b"{}\n")
        self.assertFalse(too_large)


if __name__ == "__main__":
    unittest.main()
