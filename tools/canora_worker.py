#!/usr/bin/env python3
"""Offline Canora Russian ONNX worker. Receives one JSON object on stdin."""

from __future__ import annotations

import argparse
import importlib.util
import json
import re
import sys
import wave
from pathlib import Path


def _load_g2p(model_dir: Path):
    module_path = model_dir / "g2p_ru.py"
    spec = importlib.util.spec_from_file_location("automindai_canora_g2p", module_path)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"Cannot load Russian G2P module: {module_path}")
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    return module.RussianG2P()


def _sentence_chunks(text: str) -> list[str]:
    parts = [part.strip() for part in re.split(r"(?<=[.!?…])\s+", text) if part.strip()]
    return parts or [text.strip()]


def _write_pcm16(path: Path, samples, sample_rate: int = 24_000) -> None:
    import numpy as np

    audio = np.asarray(samples, dtype=np.float32).reshape(-1)
    if audio.size == 0 or not np.isfinite(audio).all():
        raise RuntimeError("The ONNX model returned empty or non-finite audio.")
    peak = float(np.max(np.abs(audio)))
    if peak > 1.5:
        raise RuntimeError("The ONNX model returned audio outside the expected amplitude range.")
    audio = np.clip(audio, -1.0, 1.0)
    pcm = (audio * 32767.0).astype("<i2", copy=False).tobytes()
    with wave.open(str(path), "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(sample_rate)
        wav.writeframes(pcm)


def _synthesize_text(text: str, g2p, session, vocab: dict, voice, speed: float):
    import numpy as np

    phonemes, _ = g2p(text)
    if not phonemes:
        raise RuntimeError("Russian G2P returned no phonemes.")
    if len(phonemes) > 500:
        words = text.split()
        if len(words) < 2:
            raise RuntimeError("A single word exceeded the Canora 500-phoneme limit.")
        midpoint = max(1, len(words) // 2)
        left = _synthesize_text(" ".join(words[:midpoint]), g2p, session, vocab, voice, speed)
        right = _synthesize_text(" ".join(words[midpoint:]), g2p, session, vocab, voice, speed)
        return np.concatenate((left, np.zeros(2400, dtype=np.float32), right))

    ids = [0] + [vocab[p] for p in phonemes if p in vocab] + [0]
    if len(ids) <= 2:
        raise RuntimeError("No Canora vocabulary tokens were produced for the input text.")
    style_index = min(max(len(phonemes) - 1, 0), voice.shape[0] - 1)
    outputs = session.run(None, {
        "input_ids": np.asarray([ids], dtype=np.int64),
        "style": voice[style_index][None, :].astype(np.float32, copy=False),
        "speed": np.asarray([speed], dtype=np.float32),
    })
    return np.asarray(outputs[0], dtype=np.float32).reshape(-1)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--model-dir", required=True, type=Path)
    parser.add_argument("--onnx-model", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()

    try:
        request = json.load(sys.stdin)
        text = request.get("text", "")
        speed = float(request.get("speed", 1.0))
        if not isinstance(text, str) or not text.strip() or len(text.encode("utf-8")) > 16_384:
            raise ValueError("Text must contain 1..16384 UTF-8 bytes.")
        if not 0.5 <= speed <= 2.0:
            raise ValueError("Speed must be between 0.5 and 2.0.")

        import numpy as np
        import onnxruntime as ort

        model_dir = args.model_dir.resolve()
        config_path = model_dir / "config.json"
        voice_path = model_dir / "voices" / "vera.bin"
        onnx_path = args.onnx_model.resolve()
        for required in (config_path, voice_path, onnx_path):
            if not required.is_file():
                raise FileNotFoundError(f"Required Canora file is missing: {required}")

        with config_path.open("r", encoding="utf-8") as handle:
            vocab = json.load(handle)["vocab"]
        voice = np.fromfile(voice_path, dtype=np.float32)
        if voice.size != 510 * 256:
            raise RuntimeError("Canora vera.bin must contain exactly 510x256 float32 values.")
        voice = voice.reshape(510, 256)

        g2p = _load_g2p(model_dir)
        options = ort.SessionOptions()
        options.intra_op_num_threads = 2
        options.inter_op_num_threads = 1
        session = ort.InferenceSession(
            str(onnx_path),
            sess_options=options,
            providers=["CPUExecutionProvider"],
        )

        chunks = [
            _synthesize_text(sentence, g2p, session, vocab, voice, speed)
            for sentence in _sentence_chunks(text.strip())
        ]
        silence = np.zeros(2400, dtype=np.float32)
        combined = chunks[0]
        for chunk in chunks[1:]:
            combined = np.concatenate((combined, silence, chunk))
        _write_pcm16(args.output, combined)
        print(json.dumps({"ok": True, "sample_rate": 24000}))
        return 0
    except Exception as error:
        print(json.dumps({"ok": False, "error": str(error)[:1000]}, ensure_ascii=False))
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
