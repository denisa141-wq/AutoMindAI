import importlib.util
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "validate_voice_pipeline.py"
SPEC = importlib.util.spec_from_file_location("automindai_voice_smoke", SCRIPT)
SMOKE = importlib.util.module_from_spec(SPEC)
assert SPEC and SPEC.loader
SPEC.loader.exec_module(SMOKE)


class VoicePipelineSmokeScriptTests(unittest.TestCase):
    def test_validates_ordered_ipa_phone_timings(self):
        count, end_ms = SMOKE._validate_timings([
            {"phoneme": "m", "offset_ms": 0, "duration_ms": 70},
            {"phoneme": "ɐ", "offset_ms": 70, "duration_ms": 90},
        ])
        self.assertEqual((count, end_ms), (2, 160))

    def test_rejects_empty_timings(self):
        with self.assertRaisesRegex(RuntimeError, "no phone timings"):
            SMOKE._validate_timings([])

    def test_rejects_overlapping_or_out_of_order_timings(self):
        with self.assertRaisesRegex(RuntimeError, "outside the accepted bounds"):
            SMOKE._validate_timings([
                {"phoneme": "m", "offset_ms": 0, "duration_ms": 100},
                {"phoneme": "ɐ", "offset_ms": 90, "duration_ms": 50},
            ])

    def test_rejects_more_than_protocol_limit(self):
        events = [
            {"phoneme": "a", "offset_ms": index * 10, "duration_ms": 5}
            for index in range(513)
        ]
        with self.assertRaisesRegex(RuntimeError, "limit 512"):
            SMOKE._validate_timings(events)

    def test_rejects_malformed_worker_json(self):
        with self.assertRaisesRegex(RuntimeError, "valid JSON"):
            SMOKE._parse_worker_result("not-json")


if __name__ == "__main__":
    unittest.main()
