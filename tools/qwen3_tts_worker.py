#!/usr/bin/env python3
"""Resident offline Qwen3-TTS worker for AutoMindAI (newline-delimited JSON)."""

from __future__ import annotations

import argparse
import json
import math
import os
import sys
from pathlib import Path
from typing import Any

MAX_TEXT_BYTES = 16_384
MAX_INSTRUCTION_BYTES = 2_048
MAX_AUDIO_SECONDS = 120


def _reply(payload: dict[str, Any]) -> None:
    print(json.dumps(payload, ensure_ascii=False, separators=(",", ":")), flush=True)


def _load_model(model_dir: Path, device: str):
    if not (model_dir / "config.json").is_file():
        raise RuntimeError(f"Model config.json not found: {model_dir}")
    if not (model_dir / "speech_tokenizer").is_dir():
        raise RuntimeError("The model folder is incomplete: speech_tokenizer assets are missing.")
    os.environ["HF_HUB_OFFLINE"] = "1"
    os.environ["TRANSFORMERS_OFFLINE"] = "1"

    import torch
    from qwen_tts import Qwen3TTSModel

    selected = device
    if selected == "auto":
        selected = "cuda:0" if torch.cuda.is_available() else "cpu"
    if selected.startswith("cuda") and not torch.cuda.is_available():
        raise RuntimeError("CUDA was requested but PyTorch cannot access a CUDA device.")
    dtype = torch.float16 if selected.startswith("cuda") else torch.float32
    return Qwen3TTSModel.from_pretrained(
        str(model_dir),
        device_map=selected,
        dtype=dtype,
        local_files_only=True,
    )


def _write_wav(path: Path, samples: Any, sample_rate: int) -> None:
    import numpy as np
    import soundfile as sf

    audio = np.asarray(samples, dtype=np.float32).reshape(-1)
    if audio.size == 0 or not np.isfinite(audio).all():
        raise RuntimeError("Qwen3-TTS returned empty or non-finite audio.")
    if sample_rate < 8_000 or sample_rate > 192_000:
        raise RuntimeError(f"Unsupported sample rate: {sample_rate}")
    if audio.size > sample_rate * MAX_AUDIO_SECONDS:
        raise RuntimeError("Generated audio exceeds the 120-second safety limit.")
    peak = float(np.max(np.abs(audio)))
    if not math.isfinite(peak) or peak > 1.5:
        raise RuntimeError("Generated audio amplitude is outside the accepted range.")
    path.parent.mkdir(parents=True, exist_ok=True)
    sf.write(str(path), np.clip(audio, -1.0, 1.0), sample_rate, subtype="PCM_16")


def _handle(model, request: dict[str, Any]) -> dict[str, Any]:
    text = request.get("text")
    instruction = request.get("instruction", "")
    language = request.get("language", "Russian")
    output = request.get("output")
    if not isinstance(text, str) or not text.strip() or len(text.encode("utf-8")) > MAX_TEXT_BYTES:
        raise ValueError("text must contain 1..16384 UTF-8 bytes")
    if not isinstance(instruction, str) or len(instruction.encode("utf-8")) > MAX_INSTRUCTION_BYTES:
        raise ValueError("instruction must be a string no longer than 2048 UTF-8 bytes")
    if language != "Russian":
        raise ValueError("This AutoMindAI worker currently accepts language=Russian only")
    if not isinstance(output, str) or not output.strip():
        raise ValueError("output must be a non-empty local WAV path")

    wavs, sample_rate = model.generate_voice_design(
        text=text,
        language=language,
        instruct=instruction,
    )
    if not wavs:
        raise RuntimeError("Qwen3-TTS returned no audio.")
    _write_wav(Path(output), wavs[0], int(sample_rate))
    return {"ok": True, "sample_rate": int(sample_rate), "channels": 1}


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--model-dir", required=True, type=Path)
    parser.add_argument("--device", choices=("auto", "cpu", "cuda:0"), default="auto")
    args = parser.parse_args()

    try:
        model = _load_model(args.model_dir.resolve(), args.device)
    except Exception as exc:
        _reply({"ready": False, "error": f"Model initialization failed: {exc}"})
        return 2

    _reply({"ready": True})
    for line in sys.stdin:
        if len(line.encode("utf-8")) > MAX_TEXT_BYTES + MAX_INSTRUCTION_BYTES + 8192:
            _reply({"ok": False, "error": "Request line exceeds the maximum size."})
            continue
        try:
            request = json.loads(line)
            if not isinstance(request, dict):
                raise ValueError("Request must be a JSON object.")
            if request.get("command") == "shutdown":
                break
            _reply(_handle(model, request))
        except Exception as exc:
            _reply({"ok": False, "error": f"Synthesis failed: {exc}"})
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
