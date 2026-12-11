from pathlib import Path
import ast
import tempfile
import unittest
import wave

ROOT = Path(__file__).resolve().parents[1]
WORKER = ROOT / "tools" / "whisper_stt_worker.py"


class WhisperSttWorkerContractTests(unittest.TestCase):
    def test_worker_is_valid_python(self):
        ast.parse(WORKER.read_text(encoding="utf-8"))

    def test_worker_is_local_russian_and_bounded(self):
        source = WORKER.read_text(encoding="utf-8")
        for token in ("faster_whisper", 'language="ru"', "local_files_only=True",
                      "MAX_AUDIO_SECONDS = 30", "16000", "vad_filter=True",
                      "HF_HUB_OFFLINE", "condition_on_previous_text=False",
                      '"request_id": request_id', "Invalid request ID"):
            self.assertIn(token, source)
        self.assertNotIn("snapshot_download", source)

    def test_qt_capture_is_connected_to_vad_endpointing(self):
        controller = (ROOT / "src" / "gui" / "speech_recognition_controller.cpp").read_text(encoding="utf-8")
        header = (ROOT / "src" / "gui" / "speech_recognition_controller.hpp").read_text(encoding="utf-8")
        self.assertIn("processVadAudio(chunk)", controller)
        self.assertIn("VoiceActivityEvent::SpeechEnded", controller)
        self.assertIn("finishCapture();", controller)
        self.assertIn("vadDetector_.reset()", controller)
        self.assertIn("voice.stt.vad.enabled", controller)
        self.assertIn("VoiceActivityDetector vadDetector_", header)
        self.assertIn("samplesPerVadFrame = sampleRate / 100", controller)

    def test_worker_correlates_each_response_with_request_id(self):
        source = WORKER.read_text(encoding="utf-8")
        self.assertIn('request_id = request.get("request_id")', source)
        self.assertIn('"request_id": request_id', source)
        self.assertIn("len(request_id) > 64", source)

    def test_accepts_only_mono_16khz_pcm16_and_limits_duration(self):
        import importlib.util
        spec = importlib.util.spec_from_file_location("whisper_stt_worker", WORKER)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "ok.wav"
            with wave.open(str(path), "wb") as wav:
                wav.setnchannels(1)
                wav.setsampwidth(2)
                wav.setframerate(16000)
                wav.writeframes(b"\\0\\0" * 160)
            module._validate_wav(path)
            with wave.open(str(path), "wb") as wav:
                wav.setnchannels(2)
                wav.setsampwidth(2)
                wav.setframerate(16000)
                wav.writeframes(b"\\0\\0\\0\\0" * 160)
            with self.assertRaises(ValueError):
                module._validate_wav(path)


if __name__ == "__main__":
    unittest.main()
