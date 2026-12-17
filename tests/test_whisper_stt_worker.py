"""Unit tests for the bounded offline Whisper worker; no model download required."""
from __future__ import annotations

import importlib.util
import io
import tempfile
import unittest
import wave
from pathlib import Path

WORKER_PATH = Path(__file__).resolve().parents[1] / "tools" / "whisper_stt_worker.py"
SPEC = importlib.util.spec_from_file_location("whisper_stt_worker", WORKER_PATH)
assert SPEC and SPEC.loader
WORKER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(WORKER)


class WhisperWorkerTests(unittest.TestCase):
    def _wav(self, *, channels: int = 1, rate: int = 16000, frames: int = 1600) -> Path:
        temp = tempfile.NamedTemporaryFile(suffix=".wav", delete=False)
        temp.close()
        path = Path(temp.name)
        with wave.open(str(path), "wb") as wav:
            wav.setnchannels(channels)
            wav.setsampwidth(2)
            wav.setframerate(rate)
            wav.writeframes(b"\0\0" * frames * channels)
        self.addCleanup(path.unlink, missing_ok=True)
        return path

    def test_accepts_mono_16khz_pcm16(self):
        WORKER._validate_wav(self._wav())

    def test_rejects_stereo(self):
        with self.assertRaisesRegex(ValueError, "mono 16 kHz PCM16"):
            WORKER._validate_wav(self._wav(channels=2))

    def test_rejects_wrong_sample_rate(self):
        with self.assertRaisesRegex(ValueError, "mono 16 kHz PCM16"):
            WORKER._validate_wav(self._wav(rate=48000))

    def test_rejects_empty_audio(self):
        with self.assertRaisesRegex(ValueError, "duration"):
            WORKER._validate_wav(self._wav(frames=0))

    def test_rejects_missing_file(self):
        with self.assertRaisesRegex(ValueError, "missing"):
            WORKER._validate_wav(Path(tempfile.gettempdir()) / "automindai-no-such-audio.wav")

    def test_bounded_reader_discards_oversized_line_and_recovers(self):
        stream = io.BytesIO(b"x" * (WORKER.MAX_REQUEST_BYTES + 100) + b"\n{}\n")
        lines = list(WORKER._bounded_lines(stream))
        self.assertEqual(lines, [None, b"{}\n"])

    def test_bounded_reader_accepts_maximum_size_line(self):
        line = b"x" * (WORKER.MAX_REQUEST_BYTES - 1) + b"\n"
        self.assertEqual(list(WORKER._bounded_lines(io.BytesIO(line))), [line])

    def test_error_text_is_bounded(self):
        result = WORKER._safe_error(RuntimeError("x" * 5000))
        self.assertLessEqual(len(result), WORKER.MAX_ERROR_BYTES)
        self.assertNotIn('C:/private/', WORKER._safe_error(RuntimeError('C:/private/audio.wav')))


if __name__ == "__main__":
    unittest.main()
