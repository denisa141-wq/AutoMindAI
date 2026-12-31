import io
import wave
from types import SimpleNamespace
import numpy as np
import pytest
from app.engines import SpeechEngines

class FakeModel:
    def transcribe(self, audio, **kwargs):
        assert isinstance(audio, np.ndarray)
        assert audio.dtype == np.float32
        assert kwargs["language"] == "ru"
        return iter([SimpleNamespace(text=" Привет "), SimpleNamespace(text=" мир ")]), SimpleNamespace(
            language="ru", language_probability=0.99
        )

def wav_bytes():
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(16000)
        w.writeframes(b"\\x00\\x00" * 1600)
    return buf.getvalue()

def test_transcribe_decodes_wav_to_float32(monkeypatch):
    engines = SpeechEngines(SimpleNamespace(model_cache="/tmp", whisper_model="small",
        whisper_device="cpu", whisper_compute_type="int8", whisper_model_path=""))
    monkeypatch.setattr(engines, "whisper", lambda: FakeModel())
    result = engines.transcribe(wav_bytes(), language="ru")
    assert result["text"] == "Привет мир"
    assert result["language"] == "ru"

def test_transcribe_rejects_stereo_or_wrong_sample_rate():
    engines = SpeechEngines(SimpleNamespace())
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(44100)
        w.writeframes(b"\\x00\\x00\\x00\\x00" * 100)
    with pytest.raises(ValueError):
        engines.transcribe(buf.getvalue())
