from __future__ import annotations
import io
import logging
import os
import threading
import wave

logger = logging.getLogger(__name__)


class EngineUnavailable(RuntimeError):
    pass


def _flash_attention_available(torch_module, device_map: str) -> bool:
    """Check FlashAttention 2's CUDA and GPU requirements before selecting it.

    The extension is an optional optimization. Its import may succeed on a GPU
    architecture that its CUDA kernels do not support, so import success alone
    is not sufficient. Current FlashAttention-2 CUDA builds support Ampere,
    Ada and Hopper (compute capability 8.x/9.x); other devices use PyTorch's
    default attention implementation.
    """
    if not isinstance(device_map, str) or not device_map.startswith("cuda"):
        return False

    cuda = getattr(torch_module, "cuda", None)
    try:
        if cuda is None or not cuda.is_available():
            logger.info("CUDA is unavailable; using the default attention backend")
            return False
        major, minor = cuda.get_device_capability(device_map)
    except Exception as exc:
        logger.info("FlashAttention 2 GPU compatibility probe failed (%s); using the default attention backend", type(exc).__name__)
        return False

    if major not in (8, 9):
        logger.info(
            "FlashAttention 2 does not support CUDA compute capability %s.%s; using the default attention backend",
            major, minor,
        )
        return False

    try:
        import flash_attn  # noqa: F401
    except Exception as exc:
        logger.info("FlashAttention 2 unavailable; using the default attention backend (%s)", type(exc).__name__)
        return False
    return True


class SpeechEngines:
    """Lazy model holder. Models load only when the relevant endpoint is first used."""
    def __init__(self, settings):
        self.settings = settings
        self._lock = threading.RLock()
        # Both inference backends share one model/device per gateway. Serialize
        # Whisper inference to bound peak RAM and avoid concurrent model access.
        self._whisper_infer_lock = threading.Lock()
        self._tts_infer_lock = threading.Lock()
        self._whisper = None
        self._tts = None

    def whisper(self):
        with self._lock:
            if self._whisper is None:
                try:
                    from faster_whisper import WhisperModel
                    model_ref = self.settings.whisper_model_path or self.settings.whisper_model
                    self._whisper = WhisperModel(
                        model_ref,
                        device=self.settings.whisper_device,
                        compute_type=self.settings.whisper_compute_type,
                        cpu_threads=max(1, min(os.cpu_count() or 2, 8)),
                        download_root=self.settings.model_cache,
                        local_files_only=bool(self.settings.whisper_model_path),
                    )
                except Exception as exc:
                    raise EngineUnavailable(f"Faster-Whisper unavailable: {type(exc).__name__}") from exc
            return self._whisper

    def transcribe(self, audio: bytes, language: str = "ru") -> dict:
        # Validate and normalize the WAV container before handing it to PyAV.
        try:
            with wave.open(io.BytesIO(audio), "rb") as wav:
                if wav.getnchannels() != 1 or wav.getsampwidth() != 2 or wav.getframerate() != 16000:
                    raise ValueError("Expected mono PCM16 WAV at 16 kHz")
                if wav.getnframes() <= 0 or wav.getnframes() > 480_000:
                    raise ValueError("Audio duration is outside the allowed range")
        except (wave.Error, EOFError) as exc:
            raise ValueError("Invalid PCM WAV file") from exc
        try:
            import numpy as np
            import soundfile as sf
            samples, sample_rate = sf.read(io.BytesIO(audio), dtype="float32")
        except Exception as exc:
            raise ValueError("Unable to decode PCM WAV audio") from exc
        if sample_rate != 16000 or samples.ndim != 1:
            raise ValueError("Expected mono audio sampled at 16 kHz")
        model = self.whisper()
        with self._whisper_infer_lock:
            segments, info = model.transcribe(
                np.asarray(samples, dtype=np.float32), language=language, task="transcribe",
                beam_size=3, vad_filter=True
            )
            # Consume the lazy segment iterator while holding the lock: some
            # backends defer actual inference until iteration begins.
            text = " ".join(segment.text.strip() for segment in segments).strip()
        if not text:
            raise ValueError("No speech detected")
        return {"text": text, "language": info.language, "language_probability": info.language_probability}

    def tts(self):
        with self._lock:
            if self._tts is None:
                if self.settings.tts_device_map == "cpu" and not self.settings.allow_cpu_tts:
                    raise EngineUnavailable("Qwen3-TTS CPU mode is disabled; enable only after capacity testing")
                try:
                    import torch
                    from qwen_tts import Qwen3TTSModel
                    dtype = getattr(torch, self.settings.tts_dtype, None)
                    if dtype is None:
                        raise ValueError("Unsupported QWEN_TTS_DTYPE")
                    kwargs = {"device_map": self.settings.tts_device_map, "dtype": dtype}
                    if _flash_attention_available(torch, self.settings.tts_device_map):
                        kwargs["attn_implementation"] = "flash_attention_2"
                    self._tts = Qwen3TTSModel.from_pretrained(self.settings.tts_model, **kwargs)
                except Exception as exc:
                    raise EngineUnavailable(f"Qwen3-TTS unavailable: {type(exc).__name__}") from exc
            return self._tts

    def synthesize_wav(self, text: str, speaker: str, language: str) -> bytes:
        model = self.tts()
        try:
            import numpy as np
            import soundfile as sf
            with self._tts_infer_lock:  # one generation at a time on the device
                wavs, sample_rate = model.generate_custom_voice(
                    text=text, language=language, speaker=speaker
                )
            output = io.BytesIO()
            sf.write(output, np.asarray(wavs[0]), sample_rate, format="WAV", subtype="PCM_16")
            return output.getvalue()
        except Exception as exc:
            raise EngineUnavailable(f"Qwen3-TTS inference failed: {type(exc).__name__}") from exc

    def status(self):
        return {
            "faster_whisper": "loaded" if self._whisper is not None else "not_loaded",
            "qwen3_tts": "loaded" if self._tts is not None else "not_loaded",
            "tts_model": self.settings.tts_model,
            "tts_device": self.settings.tts_device_map,
        }
