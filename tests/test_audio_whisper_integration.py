"""Contract test: hardened audio assembler output is accepted by Whisper worker."""
import importlib.util
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
def load_module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    assert spec and spec.loader
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module

PROTOCOL = load_module("audio_session_protocol", ROOT / "tools" / "audio_session_protocol.py")
WORKER = load_module("whisper_stt_worker", ROOT / "tools" / "whisper_stt_worker.py")

class AudioWhisperIntegrationTests(unittest.TestCase):
    def test_assembled_wav_is_accepted_by_whisper_worker(self):
        with tempfile.TemporaryDirectory() as temp:
            assembler = PROTOCOL.AudioSessionAssembler("session-1", temp)
            start = PROTOCOL.encode_control("audio.start", session_id="session-1", request_id="req-1")
            assembler.start(start)
            assembler.add_chunk("req-1", 0, b"\\0\\0" * 1600)
            end = PROTOCOL.encode_control("audio.end", session_id="session-1",
                                          request_id="req-1", sequence=0)
            wav_path = assembler.finish(end)
            try:
                WORKER._validate_wav(wav_path)
            finally:
                wav_path.unlink(missing_ok=True)

if __name__ == "__main__":
    unittest.main()
