#!/usr/bin/env python3
"""Resident offline Qwen3-TTS worker for AutoMindAI (newline-delimited JSON)."""

from __future__ import annotations

import argparse
import json
import math
import os
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Any

MAX_TEXT_BYTES = 16_384
MAX_INSTRUCTION_BYTES = 2_048
MAX_AUDIO_SECONDS = 120
MAX_PROTOCOL_LINE_BYTES = 65_536


def _reject_duplicate_json_keys(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
    result: dict[str, Any] = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"Duplicate JSON field: {key}")
        result[key] = value
    return result


def _decode_request(line: bytes) -> dict[str, Any]:
    if len(line) > MAX_PROTOCOL_LINE_BYTES:
        raise ValueError("Request line exceeds the 65536-byte protocol limit.")
    decoded = line.decode("utf-8", errors="strict")
    request = json.loads(decoded, object_pairs_hook=_reject_duplicate_json_keys)
    if not isinstance(request, dict):
        raise ValueError("Request must be a JSON object.")
    if request.get("command") == "shutdown":
        if set(request) != {"command"}:
            raise ValueError("Shutdown command cannot contain extra fields.")
        return request
    allowed = {"text", "instruction", "language", "output"}
    unknown = set(request) - allowed
    if unknown:
        raise ValueError("Unsupported request fields: " + ", ".join(sorted(unknown)))
    return request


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



def _extract_phone_timings(alignment: dict[str, Any], max_events: int = 512) -> list[dict[str, Any]]:
    """Validate MFA phone intervals and convert seconds to millisecond offsets."""
    tiers = alignment.get("tiers")
    if not isinstance(tiers, dict):
        return []
    entries = []
    for tier_name, tier in tiers.items():
        if "phone" not in str(tier_name).lower() or not isinstance(tier, dict):
            continue
        values = tier.get("entries")
        if isinstance(values, list):
            entries.extend(values)
    timings: list[dict[str, Any]] = []
    previous_end_ms = 0
    for entry in entries:
        if not isinstance(entry, list) or len(entry) != 3:
            return []
        begin, end, label = entry
        if (not isinstance(begin, (int, float)) or isinstance(begin, bool) or
                not isinstance(end, (int, float)) or isinstance(end, bool) or
                not math.isfinite(begin) or not math.isfinite(end) or
                not isinstance(label, str) or not label.strip()):
            return []
        start_ms = int(round(begin * 1000.0))
        end_ms = int(round(end * 1000.0))
        duration_ms = end_ms - start_ms
        if (start_ms < 0 or end_ms > MAX_AUDIO_SECONDS * 1000 or
                start_ms < previous_end_ms or duration_ms <= 0 or duration_ms > 2000):
            return []
        previous_end_ms = end_ms
        if label.strip().lower() in {"sil", "sp", "spn", "<eps>", "silence"}:
            continue
        timings.append({
            "phoneme": label.strip(),
            "offset_ms": start_ms,
            "duration_ms": duration_ms,
        })
        if len(timings) > max_events:
            return []
    return timings


def _run_russian_forced_alignment(audio_path: Path, text: str) -> list[dict[str, Any]]:
    """Optional local MFA alignment; absence or failure preserves approximate lip sync."""
    executable = os.environ.get("AUTOMINDAI_MFA_EXECUTABLE", "").strip()
    if not executable:
        return []
    dictionary = os.environ.get("AUTOMINDAI_MFA_DICTIONARY", "russian_mfa").strip()
    acoustic_model = os.environ.get("AUTOMINDAI_MFA_ACOUSTIC_MODEL", "russian_mfa").strip()
    if not dictionary or not acoustic_model:
        return []
    try:
        with tempfile.TemporaryDirectory(prefix="automindai_qwen_mfa_") as temporary:
            work = Path(temporary)
            transcript = work / "transcript.txt"
            output = work / "alignment.json"
            transcript.write_text(text, encoding="utf-8")
            command = [
                executable, "align_one", str(audio_path), str(transcript),
                dictionary, acoustic_model, str(output),
                "--output_format", "json", "--clean", "--num_jobs", "1",
            ]
            child_env = os.environ.copy()
            child_env["MFA_ROOT_DIR"] = os.environ.get(
                "MFA_ROOT_DIR", str(Path.home() / "Documents" / "MFA"))
            mfa_environment = os.environ.get("AUTOMINDAI_MFA_ENV_ROOT", "").strip()
            if mfa_environment:
                root = Path(mfa_environment)
                runtime_dirs = [
                    root / "Scripts", root / "Library" / "bin",
                    root / "Library" / "mingw-w64" / "bin", root / "bin",
                ]
                existing = [str(item) for item in runtime_dirs if item.is_dir()]
                child_env["PATH"] = os.pathsep.join(existing + [child_env.get("PATH", "")])
            completed = subprocess.run(
                command, capture_output=True, text=True, timeout=180,
                check=False, env=child_env,
            )
            if completed.returncode != 0 or not output.is_file():
                return []
            alignment = json.loads(output.read_text(encoding="utf-8"))
            return _extract_phone_timings(alignment)
    except (OSError, subprocess.SubprocessError, json.JSONDecodeError, ValueError):
        return []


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
    output_path = Path(output)
    if not output_path.is_absolute():
        raise ValueError("output must be an absolute temporary WAV path")
    if output_path.is_symlink() or not output_path.is_file():
        raise ValueError("output must refer to an existing regular temporary file")

    wavs, sample_rate = model.generate_voice_design(
        text=text,
        language=language,
        instruct=instruction,
    )
    if not wavs:
        raise RuntimeError("Qwen3-TTS returned no audio.")
    _write_wav(output_path, wavs[0], int(sample_rate))
    phoneme_timings = _run_russian_forced_alignment(output_path, text)
    return {"ok": True, "sample_rate": int(sample_rate), "channels": 1,
            "phoneme_timings": phoneme_timings,
            "alignment_source": "montreal-forced-aligner" if phoneme_timings else "unavailable"}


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
    while True:
        line = sys.stdin.buffer.readline(MAX_PROTOCOL_LINE_BYTES + 1)
        if not line:
            break
        if len(line) > MAX_PROTOCOL_LINE_BYTES:
            while line and not line.endswith(b"\n"):
                line = sys.stdin.buffer.readline(MAX_PROTOCOL_LINE_BYTES + 1)
            _reply({"ok": False, "error": "Request line exceeds the 65536-byte protocol limit."})
            continue
        try:
            request = _decode_request(line)
            if request.get("command") == "shutdown":
                break
            _reply(_handle(model, request))
        except (UnicodeDecodeError, json.JSONDecodeError, ValueError, TypeError) as exc:
            _reply({"ok": False, "error": f"Invalid synthesis request: {exc}"})
        except Exception as exc:
            _reply({"ok": False, "error": f"Synthesis failed: {exc}"})
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
