from dataclasses import dataclass
import os

@dataclass(frozen=True)
class Settings:
    api_token: str = os.getenv("AUTOMINDAI_SPEECH_TOKEN", "")
    whisper_model: str = os.getenv("WHISPER_MODEL", "small")
    whisper_device: str = os.getenv("WHISPER_DEVICE", "cpu")
    whisper_compute_type: str = os.getenv("WHISPER_COMPUTE_TYPE", "int8")
    whisper_model_path: str = os.getenv("WHISPER_MODEL_PATH", "")
    tts_model: str = os.getenv("QWEN_TTS_MODEL", "Qwen/Qwen3-TTS-12Hz-1.7B-CustomVoice")
    tts_device_map: str = os.getenv("QWEN_TTS_DEVICE_MAP", "cuda:0")
    tts_dtype: str = os.getenv("QWEN_TTS_DTYPE", "bfloat16")
    allow_cpu_tts: bool = os.getenv("ALLOW_CPU_TTS", "false").lower() == "true"
    max_audio_bytes: int = int(os.getenv("MAX_AUDIO_BYTES", str(960_044)))
    max_text_chars: int = int(os.getenv("MAX_TEXT_CHARS", "8000"))
    model_cache: str = os.getenv("MODEL_CACHE", "/opt/automindai/models")

settings = Settings()
