#!/usr/bin/env python3
"""Run a real Canora -> Russian MFA smoke test using locally installed models.

This is intentionally an opt-in test: it downloads nothing and requires the
user to install the voice models first.
"""
from __future__ import annotations

import argparse
import json
import math
import os
import subprocess
import sys
import tempfile
import wave
from pathlib import Path
from typing import Any


DEFAULT_TEXT = "Мама мыла раму. Папа мыл пол."


def _parse_worker_result(stdout: str) -> dict[str, Any]:
    try:
        result = json.loads(stdout.strip())
    except json.JSONDecodeError as error:
        raise RuntimeError(f"Canora worker did not return valid JSON: {stdout[-1000:]}") from error
    if not isinstance(result, dict):
        raise RuntimeError("Canora worker returned an unexpected response type.")
    if not result.get("ok"):
        raise RuntimeError(str(result.get("error", "Canora synthesis failed.")))
    return result


def _validate_timings(timings: Any) -> tuple[int, int]:
    if not isinstance(timings, list) or not timings:
        raise RuntimeError("MFA returned no phone timings; real phoneme alignment is not active.")
    if len(timings) > 512:
        raise RuntimeError(f"MFA returned too many phone timings: {len(timings)} (limit 512).")

    previous_end = 0
    for index, event in enumerate(timings):
        if not isinstance(event, dict):
            raise RuntimeError(f"Phone timing {index} is not an object.")
        label = event.get("phoneme")
        start = event.get("offset_ms")
        duration = event.get("duration_ms")
        if not isinstance(label, str) or not label.strip():
            raise RuntimeError(f"Phone timing {index} has no IPA label.")
        if isinstance(start, bool) or not isinstance(start, int):
            raise RuntimeError(f"Phone timing {index} has an invalid offset.")
        if isinstance(duration, bool) or not isinstance(duration, int):
            raise RuntimeError(f"Phone timing {index} has an invalid duration.")
        end = start + duration
        if start < previous_end or start < 0 or duration <= 0 or duration > 2000 or end > 30000:
            raise RuntimeError(f"Phone timing {index} is outside the accepted bounds: {event}")
        previous_end = end
    return len(timings), previous_end


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--python", default=sys.executable, help="Python executable used by Canora")
    parser.add_argument("--model-dir", type=Path, default=Path("models/canora-russian"))
    parser.add_argument(
        "--onnx-model",
        type=Path,
        default=Path("models/canora-russian/onnx/model_quantized.onnx"),
    )
    parser.add_argument("--worker", type=Path, default=Path("tools/canora_worker.py"))
    parser.add_argument("--text", default=DEFAULT_TEXT)
    parser.add_argument("--speed", type=float, default=1.0)
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parents[1]
    model_dir = (repo_root / args.model_dir).resolve() if not args.model_dir.is_absolute() else args.model_dir
    onnx_model = (repo_root / args.onnx_model).resolve() if not args.onnx_model.is_absolute() else args.onnx_model
    worker = (repo_root / args.worker).resolve() if not args.worker.is_absolute() else args.worker

    mfa_executable = os.environ.get("AUTOMINDAI_MFA_EXECUTABLE", "").strip()
    if not mfa_executable:
        raise RuntimeError(
            "AUTOMINDAI_MFA_EXECUTABLE is not set. Run tools/setup_russian_aligner.ps1, "
            "then open a new terminal."
        )
    if not Path(mfa_executable).is_file():
        raise RuntimeError(f"Configured MFA executable does not exist: {mfa_executable}")
    for required in (worker, model_dir / "config.json", model_dir / "g2p_ru.py",
                     model_dir / "voices" / "vera.bin", onnx_model):
        if not required.is_file():
            raise FileNotFoundError(f"Required voice file is missing: {required}")

    with tempfile.TemporaryDirectory(prefix="automindai_voice_smoke_") as temporary:
        output_wav = Path(temporary) / "canora_mfa_smoke.wav"
        request = json.dumps({"text": args.text, "speed": args.speed}, ensure_ascii=False)
        command = [
            args.python, str(worker), "--model-dir", str(model_dir),
            "--onnx-model", str(onnx_model), "--output", str(output_wav),
        ]
        completed = subprocess.run(
            command, input=request, capture_output=True, text=True,
            encoding="utf-8", errors="replace", timeout=360,
            cwd=str(repo_root), check=False,
        )
        if completed.returncode != 0:
            detail = completed.stdout.strip() or completed.stderr.strip()
            raise RuntimeError(f"Canora worker failed (exit {completed.returncode}): {detail[-1500:]}")
        result = _parse_worker_result(completed.stdout)
        if result.get("alignment_source") != "montreal-forced-aligner":
            raise RuntimeError(
                "Canora synthesis completed, but MFA alignment was not produced. "
                f"Worker reported alignment_source={result.get('alignment_source')!r}. "
                f"stderr: {completed.stderr[-1000:]}"
            )
        if result.get("sample_rate") != 24000:
            raise RuntimeError(f"Unexpected sample rate: {result.get('sample_rate')!r}")
        event_count, aligned_end_ms = _validate_timings(result.get("phoneme_timings"))
        if not output_wav.is_file():
            raise RuntimeError("Canora worker reported success but did not create a WAV file.")

        with wave.open(str(output_wav), "rb") as audio:
            sample_rate = audio.getframerate()
            duration_ms = round(audio.getnframes() * 1000 / sample_rate)
            channels = audio.getnchannels()
            sample_width = audio.getsampwidth()
        if sample_rate != 24000 or channels != 1 or sample_width != 2:
            raise RuntimeError(
                f"Unexpected WAV format: {sample_rate} Hz, {channels} channel(s), {sample_width} bytes/sample."
            )
        if duration_ms <= 0 or duration_ms > 30000:
            raise RuntimeError(f"Smoke-test audio duration is outside 1..30000 ms: {duration_ms}")
        if aligned_end_ms > duration_ms + 100:
            raise RuntimeError(
                f"MFA timeline ends at {aligned_end_ms} ms but audio duration is {duration_ms} ms."
            )

        print("REAL CANORA + RUSSIAN MFA SMOKE TEST: PASSED")
        print(f"Text: {args.text}")
        print(f"Audio: {duration_ms} ms, {sample_rate} Hz, mono PCM16")
        print(f"Alignment: {event_count} IPA phone intervals, ending at {aligned_end_ms} ms")
        print("This validates synthesis and MFA output, not Unreal rig animation.")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except Exception as error:
        print(f"VOICE SMOKE TEST FAILED: {error}", file=sys.stderr)
        raise SystemExit(1)
