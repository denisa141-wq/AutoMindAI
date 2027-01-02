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


def test_whisper_inference_is_serialized():
    import threading
    import time

    state = {"active": 0, "maximum": 0}
    guard = threading.Lock()

    class ConcurrentModel:
        def transcribe(self, audio, **kwargs):
            with guard:
                state["active"] += 1
                state["maximum"] = max(state["maximum"], state["active"])
            time.sleep(0.03)
            with guard:
                state["active"] -= 1
            return iter([SimpleNamespace(text="ok")]), SimpleNamespace(
                language="ru", language_probability=1.0
            )

    engines = SpeechEngines(SimpleNamespace())
    engines.whisper = lambda: ConcurrentModel()
    errors = []

    def run():
        try:
            engines.transcribe(wav_bytes(), language="ru")
        except Exception as exc:
            errors.append(exc)

    threads = [threading.Thread(target=run) for _ in range(5)]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()

    assert not errors
    assert state["maximum"] == 1


def test_tts_inference_is_serialized():
    import threading
    import time

    state = {"active": 0, "maximum": 0}
    guard = threading.Lock()

    class ConcurrentTts:
        def generate_custom_voice(self, **kwargs):
            with guard:
                state["active"] += 1
                state["maximum"] = max(state["maximum"], state["active"])
            time.sleep(0.03)
            with guard:
                state["active"] -= 1
            return [np.zeros(160, dtype=np.float32)], 16000

    engines = SpeechEngines(SimpleNamespace())
    engines.tts = lambda: ConcurrentTts()
    errors = []

    def run():
        try:
            engines.synthesize_wav("test", "Ryan", "English")
        except Exception as exc:
            errors.append(exc)

    threads = [threading.Thread(target=run) for _ in range(5)]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()

    assert not errors
    assert state["maximum"] == 1



def _fake_tts_modules(monkeypatch, captured):
    import sys
    import types

    torch = types.ModuleType("torch")
    torch.bfloat16 = "bf16"
    torch.cuda = SimpleNamespace(
        is_available=lambda: True,
        get_device_capability=lambda _device: (8, 0),
    )
    qwen_tts = types.ModuleType("qwen_tts")

    class FakeQwen3TTSModel:
        @classmethod
        def from_pretrained(cls, model, **kwargs):
            captured["model"] = model
            captured["kwargs"] = kwargs
            return object()

    qwen_tts.Qwen3TTSModel = FakeQwen3TTSModel
    monkeypatch.setitem(sys.modules, "torch", torch)
    monkeypatch.setitem(sys.modules, "qwen_tts", qwen_tts)


def test_tts_uses_default_attention_when_flash_attention_is_unavailable(monkeypatch):
    import app.engines as engines_module

    captured = {}
    _fake_tts_modules(monkeypatch, captured)
    monkeypatch.setattr(engines_module, "_flash_attention_available", lambda *_args: False)
    settings = SimpleNamespace(
        tts_device_map="cuda:0", tts_dtype="bfloat16", allow_cpu_tts=False,
        tts_model="Qwen/Qwen3-TTS-12Hz-1.7B-CustomVoice",
    )

    assert SpeechEngines(settings).tts() is not None
    assert captured["model"] == settings.tts_model
    assert captured["kwargs"] == {"device_map": "cuda:0", "dtype": "bf16"}


def test_tts_enables_flash_attention_when_available(monkeypatch):
    import app.engines as engines_module

    captured = {}
    _fake_tts_modules(monkeypatch, captured)
    monkeypatch.setattr(engines_module, "_flash_attention_available", lambda *_args: True)
    settings = SimpleNamespace(
        tts_device_map="cuda:0", tts_dtype="bfloat16", allow_cpu_tts=False,
        tts_model="Qwen/Qwen3-TTS-12Hz-1.7B-CustomVoice",
    )

    assert SpeechEngines(settings).tts() is not None
    assert captured["kwargs"]["attn_implementation"] == "flash_attention_2"


def test_flash_attention_is_disabled_on_pre_ampere_cuda(monkeypatch):
    import app.engines as engines_module
    import types

    torch = types.SimpleNamespace(cuda=types.SimpleNamespace(
        is_available=lambda: True,
        get_device_capability=lambda _device: (7, 5),
    ))
    assert not engines_module._flash_attention_available(torch, "cuda:0")


def test_flash_attention_is_disabled_when_cuda_is_unavailable():
    import app.engines as engines_module
    import types

    torch = types.SimpleNamespace(cuda=types.SimpleNamespace(
        is_available=lambda: False,
        get_device_capability=lambda _device: (_ for _ in ()).throw(AssertionError("must not probe a missing GPU")),
    ))
    assert not engines_module._flash_attention_available(torch, "cuda:0")


def test_flash_attention_import_failure_uses_default_backend(monkeypatch):
    import builtins
    import app.engines as engines_module
    import types

    real_import = builtins.__import__

    def fail_flash_attention(name, *args, **kwargs):
        if name == "flash_attn":
            raise ImportError("extension is not installed")
        return real_import(name, *args, **kwargs)

    monkeypatch.setattr(builtins, "__import__", fail_flash_attention)
    torch = types.SimpleNamespace(cuda=types.SimpleNamespace(
        is_available=lambda: True,
        get_device_capability=lambda _device: (8, 0),
    ))
    assert not engines_module._flash_attention_available(torch, "cuda:0")
