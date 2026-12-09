from pathlib import Path
import ast
import unittest

ROOT = Path(__file__).resolve().parents[1]
WORKER = ROOT / "tools" / "qwen3_tts_worker.py"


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


if __name__ == "__main__":
    unittest.main()
