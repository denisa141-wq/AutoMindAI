from pathlib import Path
import ast
import importlib.util
import os
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
WORKER = ROOT / "tools" / "qwen3_tts_worker.py"
SPEC = importlib.util.spec_from_file_location("automindai_qwen_worker", WORKER)
QWEN = importlib.util.module_from_spec(SPEC)
assert SPEC and SPEC.loader
SPEC.loader.exec_module(QWEN)


class Qwen3TtsWorkerContractTests(unittest.TestCase):
    def test_worker_is_valid_python(self):
        ast.parse(WORKER.read_text(encoding="utf-8"))

    def test_worker_uses_local_model_and_russian_voice_design(self):
        source = WORKER.read_text(encoding="utf-8")
        for token in (
            "Qwen3TTSModel.from_pretrained",
            "local_files_only=True",
            "generate_voice_design",
            'language = request.get("language", "Russian")',
            "HF_HUB_OFFLINE",
            "TRANSFORMERS_OFFLINE",
            "speech_tokenizer",
        ):
            self.assertIn(token, source)

    def test_worker_has_bounded_request_and_audio_sizes(self):
        source = WORKER.read_text(encoding="utf-8")
        self.assertIn("MAX_TEXT_BYTES = 16_384", source)
        self.assertIn("MAX_INSTRUCTION_BYTES = 2_048", source)
        self.assertIn("MAX_AUDIO_SECONDS = 120", source)

    def test_worker_does_not_trigger_model_download_commands(self):
        source = WORKER.read_text(encoding="utf-8")
        self.assertNotIn("snapshot_download", source)
        self.assertNotIn("hf_hub_download", source)


    def test_extracts_validated_phone_intervals_and_ignores_silence(self):
        alignment = {"tiers": {"phones": {"entries": [
            [0.00, 0.04, "p"], [0.04, 0.12, "a"], [0.12, 0.18, "sil"],
            [0.18, 0.24, "m"],
        ]}}}
        self.assertEqual(QWEN._extract_phone_timings(alignment), [
            {"phoneme": "p", "offset_ms": 0, "duration_ms": 40},
            {"phoneme": "a", "offset_ms": 40, "duration_ms": 80},
            {"phoneme": "m", "offset_ms": 180, "duration_ms": 60},
        ])

    def test_rejects_malformed_overlapping_and_excessive_phone_intervals(self):
        malformed = [
            {"tiers": []},
            {"tiers": {"phones": {"entries": [[0.1, 0.05, "a"]]}}},
            {"tiers": {"phones": {"entries": [[0.0, 0.1, "p"], [0.08, 0.15, "a"]]}}},
            {"tiers": {"phones": {"entries": [[float("nan"), 0.1, "p"]]}}},
            {"tiers": {"phones": {"entries": [[0.0, 30.1, "a"]]}}},
        ]
        for alignment in malformed:
            with self.subTest(alignment=alignment):
                self.assertEqual(QWEN._extract_phone_timings(alignment), [])
        too_many = [[i * 0.02, (i + 1) * 0.02, "a"] for i in range(513)]
        self.assertEqual(QWEN._extract_phone_timings(
            {"tiers": {"phones": {"entries": too_many}}}), [])

    def test_optional_mfa_runs_and_returns_phone_json(self):
        with tempfile.TemporaryDirectory() as temporary:
            audio = Path(temporary) / "speech.wav"
            audio.write_bytes(b"wav")
            captured = {}

            def fake_run(command, **kwargs):
                captured["command"] = command
                Path(command[6]).write_text(
                    '{"tiers":{"phones":{"entries":[[0.0,0.05,"p"],[0.05,0.1,"a"]]}}}',
                    encoding="utf-8",
                )
                return type("Completed", (), {"returncode": 0})()

            with patch.dict(os.environ, {
                "AUTOMINDAI_MFA_EXECUTABLE": "mfa-test",
                "AUTOMINDAI_MFA_DICTIONARY": "russian_mfa",
                "AUTOMINDAI_MFA_ACOUSTIC_MODEL": "russian_mfa",
            }, clear=False), patch("subprocess.run", side_effect=fake_run):
                result = QWEN._run_russian_forced_alignment(audio, "папа")

            self.assertEqual(captured["command"][1], "align_one")
            self.assertEqual(captured["command"][4], "russian_mfa")
            self.assertIn("--output_format", captured["command"])
            self.assertEqual(result, [
                {"phoneme": "p", "offset_ms": 0, "duration_ms": 50},
                {"phoneme": "a", "offset_ms": 50, "duration_ms": 50},
            ])

    def test_mfa_is_optional_when_not_configured(self):
        with patch.dict(os.environ, {}, clear=True):
            self.assertEqual(QWEN._run_russian_forced_alignment(
                Path("missing.wav"), "проверка"), [])


    def test_rejects_duplicate_json_fields(self):
        with self.assertRaisesRegex(ValueError, "Duplicate JSON field"):
            QWEN._decode_request(b'{"text":"a","text":"b"}')

    def test_rejects_shutdown_with_extra_fields(self):
        with self.assertRaisesRegex(ValueError, "Shutdown command cannot contain extra fields"):
            QWEN._decode_request(b'{"command":"shutdown","text":"ignored"}')

    def test_rejects_unknown_request_fields_before_synthesis(self):
        class NeverCalledModel:
            def generate_voice_design(self, **kwargs):
                raise AssertionError("model must not be called")

        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary) / "out.wav"
            output.touch()
            request = {"text": "проверка", "output": str(output), "unexpected": True}
            with self.assertRaisesRegex(ValueError, "Unsupported request fields"):
                QWEN._decode_request(__import__("json").dumps(request).encode("utf-8"))

    def test_requires_existing_absolute_non_symlink_output_file(self):
        class NeverCalledModel:
            def generate_voice_design(self, **kwargs):
                raise AssertionError("model must not be called")

        with tempfile.TemporaryDirectory() as temporary:
            relative = Path("relative-output.wav")
            with self.assertRaisesRegex(ValueError, "absolute temporary WAV path"):
                QWEN._handle(NeverCalledModel(), {"text": "тест", "output": str(relative)})
            missing = Path(temporary) / "missing.wav"
            with self.assertRaisesRegex(ValueError, "existing regular temporary file"):
                QWEN._handle(NeverCalledModel(), {"text": "тест", "output": str(missing.resolve())})

    def test_rejects_oversized_protocol_line(self):
        with self.assertRaisesRegex(ValueError, "65536-byte protocol limit"):
            QWEN._decode_request(b" " * (QWEN.MAX_PROTOCOL_LINE_BYTES + 1))


    def test_rejects_invalid_utf8_protocol(self):
        with self.assertRaises(UnicodeDecodeError):
            QWEN._decode_request(b'{"text":"\xff"}')

    def test_rejects_symlink_output(self):
        class NeverCalledModel:
            def generate_voice_design(self, **kwargs):
                raise AssertionError("model must not be called")

        with tempfile.TemporaryDirectory() as temporary:
            target = Path(temporary) / "target.wav"
            target.touch()
            link = Path(temporary) / "link.wav"
            try:
                link.symlink_to(target)
            except (OSError, NotImplementedError):
                self.skipTest("symlink creation is not supported on this platform")
            with self.assertRaisesRegex(ValueError, "existing regular temporary file"):
                QWEN._handle(NeverCalledModel(), {"text": "тест", "output": str(link.resolve().parent / link.name)})


    def test_handle_calls_voice_design_and_returns_alignment_metadata(self):
        class FakeModel:
            def __init__(self):
                self.kwargs = None

            def generate_voice_design(self, **kwargs):
                self.kwargs = kwargs
                return ([object()], 24_000)

        model = FakeModel()
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary) / "speech.wav"
            output.touch()
            with patch.object(QWEN, "_write_wav") as write_wav, patch.object(
                QWEN, "_run_russian_forced_alignment", return_value=[
                    {"phoneme": "p", "offset_ms": 0, "duration_ms": 40}
                ]
            ):
                result = QWEN._handle(model, {
                    "text": "проверка", "instruction": "спокойный голос",
                    "language": "Russian", "output": str(output)
                })
            self.assertEqual(model.kwargs, {
                "text": "проверка", "language": "Russian", "instruct": "спокойный голос"
            })
            write_wav.assert_called_once()
            self.assertEqual(result["sample_rate"], 24_000)
            self.assertEqual(result["alignment_source"], "montreal-forced-aligner")
            self.assertEqual(len(result["phoneme_timings"]), 1)


if __name__ == "__main__":
    unittest.main()
