#!/usr/bin/env python3
"""Offline, bounded line-oriented Faster-Whisper worker for AutoMindAI."""
from __future__ import annotations

import json
import math
import os
import sys
import wave
from pathlib import Path
from typing import BinaryIO, Iterator

MAX_AUDIO_SECONDS = 30
MAX_AUDIO_BYTES = 16_000 * 2 * MAX_AUDIO_SECONDS + 44
MAX_MODEL_PATH = 4096
MAX_REQUEST_BYTES = 8192
MAX_RESPONSE_TEXT_BYTES = 16_384
MAX_ERROR_BYTES = 1024


def _reply(payload: dict) -> None:
    encoded = json.dumps(payload, ensure_ascii=False)
    sys.stdout.write(encoded + "\n")
    sys.stdout.flush()


def _bounded_lines(stream: BinaryIO) -> Iterator[bytes | None]:
    """Yield request lines, using None for an over-limit line after draining it."""
    while True:
        line = stream.readline(MAX_REQUEST_BYTES + 1)
        if not line:
            return
        if len(line) > MAX_REQUEST_BYTES and not line.endswith(b"\n"):
            while line and not line.endswith(b"\n"):
                line = stream.readline(MAX_REQUEST_BYTES + 1)
            yield None
            continue
        if len(line) > MAX_REQUEST_BYTES:
            yield None
        else:
            yield line


def _validate_wav(path: Path) -> None:
    if not path.is_file() or path.stat().st_size > MAX_AUDIO_BYTES:
        raise ValueError("Audio file is missing or exceeds the 30-second limit")
    with wave.open(str(path), "rb") as wav:
        if wav.getnchannels() != 1 or wav.getsampwidth() != 2 or wav.getframerate() != 16000:
            raise ValueError("Expected mono 16 kHz PCM16 WAV")
        if wav.getnframes() <= 0 or wav.getnframes() > 16000 * MAX_AUDIO_SECONDS:
            raise ValueError("Audio duration is outside the allowed range")


def _safe_error(exc: Exception) -> str:
    # Do not echo arbitrary exception text: it can contain local paths or huge payloads.
    message = f"{type(exc).__name__}: {exc}"
    message = " ".join(message.split())
    return message[:MAX_ERROR_BYTES]


def main() -> int:
    raw_model_dir = os.environ.get("AUTOMINDAI_WHISPER_MODEL", "").strip()
    model_dir = Path(raw_model_dir).expanduser()
    if not raw_model_dir or len(raw_model_dir) > MAX_MODEL_PATH or not model_dir.is_dir():
        _reply({"ok": False, "error": "Whisper model directory is not configured"})
        return 2

    os.environ.setdefault("HF_HUB_OFFLINE", "1")
    os.environ.setdefault("TRANSFORMERS_OFFLINE", "1")
    try:
        from faster_whisper import WhisperModel
        model = WhisperModel(
            str(model_dir),
            device=os.environ.get("AUTOMINDAI_WHISPER_DEVICE", "auto"),
            compute_type=os.environ.get("AUTOMINDAI_WHISPER_COMPUTE", "int8"),
            local_files_only=True,
        )
    except Exception as exc:
        _reply({"ok": False, "error": _safe_error(exc)})
        return 3

    _reply({"ok": True, "ready": True})
    for raw_line in _bounded_lines(sys.stdin.buffer):
        request_id = None
        try:
            if raw_line is None:
                raise ValueError("Request exceeds the 8192-byte limit")
            request = json.loads(raw_line.decode("utf-8"))
            if not isinstance(request, dict) or request.get("command") != "transcribe":
                raise ValueError("Unsupported request")
            request_id = request.get("request_id")
            if not isinstance(request_id, str) or not request_id or len(request_id) > 64:
                raise ValueError("Invalid request ID")
            raw_path = request.get("wav_path")
            if not isinstance(raw_path, str) or not raw_path or len(raw_path) > MAX_MODEL_PATH:
                raise ValueError("Invalid WAV path")
            wav_path = Path(raw_path)
            _validate_wav(wav_path)
            segments, info = model.transcribe(
                str(wav_path), language="ru", task="transcribe",
                beam_size=3, vad_filter=True, condition_on_previous_text=False,
            )
            text = " ".join(segment.text.strip() for segment in segments if segment.text.strip()).strip()
            if len(text.encode("utf-8")) > MAX_RESPONSE_TEXT_BYTES:
                raise ValueError("Recognized text exceeds the response limit")
            probability = float(info.language_probability)
            if not math.isfinite(probability) or not 0.0 <= probability <= 1.0:
                raise ValueError("Invalid language probability")
            language = str(info.language)
            if len(language) > 16:
                raise ValueError("Invalid language code")
            _reply({
                "ok": True, "request_id": request_id, "text": text,
                "language": language, "language_probability": probability,
            })
        except Exception as exc:
            _reply({"ok": False, "request_id": request_id, "error": _safe_error(exc)})
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
