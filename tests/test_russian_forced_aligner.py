from pathlib import Path
import importlib.util
import unittest

ROOT = Path(__file__).resolve().parents[1]
MODULE_PATH = ROOT / "tools" / "canora_worker.py"
SPEC = importlib.util.spec_from_file_location("automindai_canora_worker", MODULE_PATH)
WORKER = importlib.util.module_from_spec(SPEC)
assert SPEC and SPEC.loader
SPEC.loader.exec_module(WORKER)


class RussianForcedAlignerTests(unittest.TestCase):
    def test_extracts_phone_intervals_in_seconds_as_milliseconds(self):
        alignment = {
            "tiers": {
                "phones": {
                    "type": "interval",
                    "entries": [
                        [0.00, 0.04, "p"],
                        [0.04, 0.12, "a"],
                        [0.12, 0.18, "m"],
                    ],
                },
                "words": {
                    "type": "interval",
                    "entries": [[0.00, 0.18, "пам"]],
                },
            }
        }
        result = WORKER._extract_phone_timings(alignment)
        self.assertEqual(
            result,
            [
                {"phoneme": "p", "offset_ms": 0, "duration_ms": 40},
                {"phoneme": "a", "offset_ms": 40, "duration_ms": 80},
                {"phoneme": "m", "offset_ms": 120, "duration_ms": 60},
            ],
        )

    def test_ignores_silence_intervals(self):
        alignment = {"tiers": {"phones": {"entries": [
            [0.0, 0.1, "sil"], [0.1, 0.2, "ɐ"],
        ]}}}
        self.assertEqual(
            WORKER._extract_phone_timings(alignment),
            [{"phoneme": "ɐ", "offset_ms": 100, "duration_ms": 100}],
        )

    def test_rejects_malformed_or_excessive_alignment(self):
        self.assertEqual(WORKER._extract_phone_timings({"tiers": []}), [])
        self.assertEqual(
            WORKER._extract_phone_timings({"tiers": {"phones": {"entries": [[0.2, 0.1, "a"]]}}}),
            [],
        )
        entries = [[i * 0.02, (i + 1) * 0.02, "a"] for i in range(513)]
        self.assertEqual(
            WORKER._extract_phone_timings({"tiers": {"phones": {"entries": entries}}}),
            [],
        )

    def test_rejects_out_of_order_overlapping_and_out_of_range_intervals(self):
        invalid_alignments = [
            # The parser must not sort malformed input into an apparently valid order.
            {"tiers": {"phones": {"entries": [
                [0.10, 0.15, "a"], [0.00, 0.05, "p"],
            ]}}},
            {"tiers": {"phones": {"entries": [
                [0.00, 0.10, "p"], [0.08, 0.15, "a"],
            ]}}},
            {"tiers": {"phones": {"entries": [
                [float("nan"), 0.10, "p"],
            ]}}},
            {"tiers": {"phones": {"entries": [
                [0.00, 30.10, "a"],
            ]}}},
        ]
        for alignment in invalid_alignments:
            with self.subTest(alignment=alignment):
                self.assertEqual(WORKER._extract_phone_timings(alignment), [])

    def test_runs_mfa_and_reads_generated_phone_json(self):
        import os
        import tempfile
        from unittest.mock import patch

        with tempfile.TemporaryDirectory() as temporary:
            audio = Path(temporary) / "speech.wav"
            audio.write_bytes(b"wav")
            captured = {}

            def fake_run(command, **kwargs):
                captured["command"] = command
                output_path = Path(command[6])
                output_path.write_text(
                    '{"tiers":{"phones":{"entries":[[0.0,0.05,"p"],[0.05,0.1,"a"]]}}}',
                    encoding="utf-8",
                )
                return type("Completed", (), {"returncode": 0})()

            with patch.dict(os.environ, {
                "AUTOMINDAI_MFA_EXECUTABLE": "mfa-test",
                "AUTOMINDAI_MFA_DICTIONARY": "russian_mfa",
                "AUTOMINDAI_MFA_ACOUSTIC_MODEL": "russian_mfa",
            }, clear=False), patch("subprocess.run", side_effect=fake_run):
                result = WORKER._run_russian_forced_alignment(audio, "папа")

            self.assertEqual(captured["command"][1], "align_one")
            self.assertEqual(captured["command"][4], "russian_mfa")
            self.assertIn("--output_format", captured["command"])
            self.assertEqual(
                result,
                [
                    {"phoneme": "p", "offset_ms": 0, "duration_ms": 50},
                    {"phoneme": "a", "offset_ms": 50, "duration_ms": 50},
                ],
            )

    def test_aligner_is_optional_and_disabled_without_executable(self):
        import os
        previous = os.environ.pop("AUTOMINDAI_MFA_EXECUTABLE", None)
        try:
            self.assertEqual(WORKER._run_russian_forced_alignment(Path("missing.wav"), "тест"), [])
        finally:
            if previous is not None:
                os.environ["AUTOMINDAI_MFA_EXECUTABLE"] = previous


if __name__ == "__main__":
    unittest.main()
