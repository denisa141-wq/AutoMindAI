from pathlib import Path
import ast
import unittest

ROOT = Path(__file__).resolve().parents[1]


class CanoraWorkerContractTests(unittest.TestCase):
    def test_worker_is_valid_python(self):
        source = (ROOT / "tools" / "canora_worker.py").read_text(encoding="utf-8")
        ast.parse(source)

    def test_worker_uses_expected_local_assets_and_onnx_inputs(self):
        source = (ROOT / "tools" / "canora_worker.py").read_text(encoding="utf-8")
        for token in (
            "g2p_ru.py",
            "voices",
            "vera.bin",
            "input_ids",
            "style",
            "speed",
            "CPUExecutionProvider",
            "_run_russian_forced_alignment",
            "AUTOMINDAI_MFA_EXECUTABLE",
            "phoneme_timings",
            "alignment_source",
        ):
            self.assertIn(token, source)

    def test_worker_does_not_download_model_assets(self):
        source = (ROOT / "tools" / "canora_worker.py").read_text(encoding="utf-8")
        self.assertNotIn("hf_hub_download", source)
        self.assertNotIn("snapshot_download", source)


if __name__ == "__main__":
    unittest.main()
