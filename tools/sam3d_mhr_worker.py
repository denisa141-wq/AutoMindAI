#!/usr/bin/env python3
"""Resident SAM 3D Body -> raw MHR 72 expression coefficient worker.

Input: newline-delimited JSON with command="frame", frame_id, timestamp_ms,
and image_b64 containing one JPEG/PNG frame encoded as base64.
Output: newline-delimited JSON. Coefficients are kept in the source MHR
[-1, 1] parameter domain; downstream adapters must not silently reinterpret
or clamp signed model parameters.
"""
from __future__ import annotations

import argparse
import base64
import binascii
import json
import math
import sys
from pathlib import Path
from typing import Any

MAX_LINE_BYTES = 7 * 1024 * 1024
MAX_IMAGE_BYTES = 5 * 1024 * 1024
MAX_IMAGE_DIMENSION = 4096
COEFFICIENT_COUNT = 72


def _reply(payload: dict[str, Any]) -> None:
    print(json.dumps(payload, ensure_ascii=False, separators=(",", ":"), allow_nan=False), flush=True)


def _decode_frame(encoded: Any):
    if not isinstance(encoded, str) or not encoded:
        raise ValueError("image_b64 must be a non-empty base64 string")
    if len(encoded) > ((MAX_IMAGE_BYTES + 2) // 3) * 4:
        raise ValueError("encoded frame exceeds the 5 MiB limit")
    try:
        raw = base64.b64decode(encoded, validate=True)
    except (binascii.Error, ValueError) as exc:
        raise ValueError("image_b64 is not valid base64") from exc
    if not raw or len(raw) > MAX_IMAGE_BYTES:
        raise ValueError("decoded frame must contain 1..5242880 bytes")

    import cv2
    import numpy as np

    image = cv2.imdecode(np.frombuffer(raw, dtype=np.uint8), cv2.IMREAD_COLOR)
    if image is None or image.ndim != 3 or image.shape[2] != 3:
        raise ValueError("frame is not a supported color image")
    height, width = image.shape[:2]
    if min(width, height) < 64 or max(width, height) > MAX_IMAGE_DIMENSION:
        raise ValueError("frame dimensions must be between 64 and 4096 pixels")
    return cv2.cvtColor(image, cv2.COLOR_BGR2RGB)


def _validate_metadata(request: dict[str, Any]) -> tuple[int, int]:
    frame_id = request.get("frame_id")
    timestamp_ms = request.get("timestamp_ms")
    if isinstance(frame_id, bool) or not isinstance(frame_id, int) or frame_id < 0:
        raise ValueError("frame_id must be a non-negative integer")
    if (isinstance(timestamp_ms, bool) or not isinstance(timestamp_ms, int)
            or timestamp_ms < 0 or timestamp_ms > 2**53 - 1):
        raise ValueError("timestamp_ms must be a non-negative safe integer")
    return frame_id, timestamp_ms


def _select_person(outputs: Any):
    if not isinstance(outputs, (list, tuple)) or not outputs:
        return None
    # The companion represents one user. Select the largest detected person,
    # never merge coefficients from different people.
    def area(item):
        bbox = item.get("bbox") if isinstance(item, dict) else None
        if bbox is None or len(bbox) != 4:
            return -1.0
        x1, y1, x2, y2 = (float(v) for v in bbox)
        return max(0.0, x2 - x1) * max(0.0, y2 - y1)
    candidates = [item for item in outputs if isinstance(item, dict)]
    return max(candidates, key=area) if candidates else None


def _extract_coefficients(person: Any) -> list[float]:
    import numpy as np

    if not isinstance(person, dict) or "expr_params" not in person:
        raise ValueError("SAM 3D Body output does not contain expr_params")
    values = np.asarray(person["expr_params"], dtype=np.float64).reshape(-1)
    if values.size != COEFFICIENT_COUNT:
        raise ValueError(f"expected {COEFFICIENT_COUNT} MHR face coefficients, got {values.size}")
    if not np.isfinite(values).all():
        raise ValueError("SAM 3D Body returned non-finite face coefficients")
    # Keep raw signed values. The MHR documentation describes a typical
    # coefficient range of [-1, 1], but do not hard-clip model output here.
    if np.max(np.abs(values)) > 4.0:
        raise ValueError("MHR face coefficient magnitude exceeds the safety bound of 4")
    return [float(value) for value in values]


def _load_estimator(checkpoint: Path, mhr_path: Path):
    import torch
    from sam_3d_body import load_sam_3d_body, SAM3DBodyEstimator

    if not torch.cuda.is_available():
        raise RuntimeError(
            "SAM 3D Body upstream estimator currently moves inference batches to CUDA; "
            "a CUDA-enabled PyTorch runtime and compatible GPU are required."
        )
    if not checkpoint.is_file():
        raise FileNotFoundError(f"SAM 3D Body checkpoint not found: {checkpoint}")
    if not mhr_path.exists():
        raise FileNotFoundError(f"MHR assets path not found: {mhr_path}")
    device = torch.device("cuda")
    model, model_cfg = load_sam_3d_body(
        str(checkpoint), device=device, mhr_path=str(mhr_path)
    )
    # No detector is used: the estimator treats the supplied frame as one crop.
    # This avoids downloading or loading an unrelated person detector.
    return SAM3DBodyEstimator(
        sam_3d_body_model=model,
        model_cfg=model_cfg,
        human_detector=None,
        human_segmentor=None,
        fov_estimator=None,
    )


def _handle_frame(estimator, request: dict[str, Any]) -> dict[str, Any]:
    frame_id, timestamp_ms = _validate_metadata(request)
    image = _decode_frame(request.get("image_b64"))
    outputs = estimator.process_one_image(image, inference_type="body")
    person = _select_person(outputs)
    if person is None:
        return {
            "ok": True,
            "frame_id": frame_id,
            "timestamp_ms": timestamp_ms,
            "type": "avatar.mhr.expression.cleared",
            "payload": {},
            "tracking": "lost",
        }
    coefficients = _extract_coefficients(person)
    return {
        "ok": True,
        "frame_id": frame_id,
        "timestamp_ms": timestamp_ms,
        "type": "avatar.mhr.expression",
        "payload": {"coefficients": coefficients},
        "tracking": "tracked",
        "coefficient_domain": "mhr_signed",
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--checkpoint", required=True, type=Path)
    parser.add_argument("--mhr-assets", required=True, type=Path)
    args = parser.parse_args()

    try:
        estimator = _load_estimator(args.checkpoint.resolve(), args.mhr_assets.resolve())
    except Exception as exc:
        _reply({"ready": False, "error": str(exc)[:1000]})
        return 2

    _reply({"ready": True, "provider": "sam-3d-body", "expression_coefficients": 72,
            "coefficient_domain": "mhr_signed", "input": "base64-image-frames"})
    last_frame_id = -1
    for line in sys.stdin:
        if len(line.encode("utf-8")) > MAX_LINE_BYTES:
            _reply({"ok": False, "error": "request exceeds the 7 MiB line limit"})
            continue
        try:
            request = json.loads(line)
            if not isinstance(request, dict):
                raise ValueError("request must be a JSON object")
            command = request.get("command")
            if command == "shutdown":
                break
            if command != "frame":
                raise ValueError("unsupported command; expected frame or shutdown")
            frame_id, _ = _validate_metadata(request)
            if frame_id <= last_frame_id:
                raise ValueError("frame_id must increase strictly")
            result = _handle_frame(estimator, request)
            last_frame_id = frame_id
            _reply(result)
        except Exception as exc:
            _reply({"ok": False, "error": str(exc)[:1000]})
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
