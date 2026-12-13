#!/usr/bin/env python3
"""Resident SAM 3D Body -> raw MHR 72 expression coefficient worker.

Input: newline-delimited JSON containing command="frame", frame_id,
timestamp_ms, image_b64, and optional bbox=[x1,y1,x2,y2] in image pixels.
Output: newline-delimited JSON only; upstream model logs are redirected to stderr.
"""
from __future__ import annotations

import argparse
import base64
import binascii
import contextlib
import json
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


def _validate_bbox(value: Any, width: int, height: int):
    """Validate an optional xyxy crop and return a float32 NumPy batch."""
    if value is None:
        return None
    import numpy as np

    if not isinstance(value, (list, tuple)) or len(value) != 4:
        raise ValueError("bbox must be [x1,y1,x2,y2]")
    try:
        x1, y1, x2, y2 = (float(v) for v in value)
    except (TypeError, ValueError, OverflowError) as exc:
        raise ValueError("bbox coordinates must be finite numbers") from exc
    if not all(np.isfinite(v) for v in (x1, y1, x2, y2)):
        raise ValueError("bbox coordinates must be finite numbers")
    if x1 < 0 or y1 < 0 or x2 > width or y2 > height or x2 <= x1 or y2 <= y1:
        raise ValueError("bbox must be a non-empty xyxy rectangle inside the frame")
    return np.asarray([[x1, y1, x2, y2]], dtype=np.float32)


def _select_person(outputs: Any):
    if not isinstance(outputs, (list, tuple)) or not outputs:
        return None

    def area(item):
        import numpy as np

        bbox = item.get("bbox") if isinstance(item, dict) else None
        if bbox is None:
            return -1.0
        try:
            values = np.asarray(bbox, dtype=np.float64).reshape(-1)
            if values.size != 4 or not np.isfinite(values).all():
                return -1.0
            x1, y1, x2, y2 = values
            return max(0.0, x2 - x1) * max(0.0, y2 - y1)
        except (TypeError, ValueError, OverflowError):
            return -1.0

    candidates = [item for item in outputs if isinstance(item, dict) and "expr_params" in item]
    if not candidates:
        return None
    return max(candidates, key=area)


def _extract_coefficients(person: Any) -> list[float]:
    import numpy as np

    if not isinstance(person, dict) or "expr_params" not in person:
        raise ValueError("SAM 3D Body output does not contain expr_params")
    values = np.asarray(person["expr_params"], dtype=np.float64).reshape(-1)
    if values.size != COEFFICIENT_COUNT:
        raise ValueError(f"expected {COEFFICIENT_COUNT} MHR face coefficients, got {values.size}")
    if not np.isfinite(values).all():
        raise ValueError("SAM 3D Body returned non-finite face coefficients")
    # Preserve the signed native MHR domain. Unreal mapping is a separate stage.
    if np.max(np.abs(values)) > 4.0:
        raise ValueError("MHR face coefficient magnitude exceeds the safety bound of 4")
    return [float(value) for value in values]


def _load_estimator(checkpoint: Path, mhr_model: Path):
    import torch
    from sam_3d_body import load_sam_3d_body, SAM3DBodyEstimator

    if not torch.cuda.is_available():
        raise RuntimeError(
            "SAM 3D Body inference requires a CUDA-enabled PyTorch runtime and compatible GPU."
        )
    if not checkpoint.is_file():
        raise FileNotFoundError(f"SAM 3D Body checkpoint not found: {checkpoint}")
    if not mhr_model.is_file():
        raise FileNotFoundError(f"MHR model file not found: {mhr_model}")
    config_candidates = (
        checkpoint.parent / "model_config.yaml",
        checkpoint.parent.parent / "model_config.yaml",
    )
    if not any(path.is_file() for path in config_candidates):
        raise FileNotFoundError(
            "model_config.yaml must be beside the checkpoint or in its parent directory"
        )

    device = torch.device("cuda")
    model, model_cfg = load_sam_3d_body(
        checkpoint_path=str(checkpoint),
        device=device,
        mhr_path=str(mhr_model),
    )
    # Without a detector, upstream treats the whole frame as one person crop.
    # A caller may provide a trusted bbox per frame to isolate the intended user.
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
    height, width = image.shape[:2]
    bboxes = _validate_bbox(request.get("bbox"), width, height)
    # Upstream estimator prints status messages; keep stdout machine-readable.
    with contextlib.redirect_stdout(sys.stderr):
        outputs = estimator.process_one_image(
            image, bboxes=bboxes, inference_type="body"
        )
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


def _read_bounded_line(stream):
    """Read one bounded line without allowing an unbounded stdin allocation."""
    raw = stream.readline(MAX_LINE_BYTES + 1)
    if not raw:
        return None, False
    if len(raw) > MAX_LINE_BYTES:
        if not raw.endswith(b"\n"):
            while raw and not raw.endswith(b"\n"):
                raw = stream.readline(MAX_LINE_BYTES + 1)
        return None, True
    return raw, False


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--checkpoint", required=True, type=Path)
    parser.add_argument("--mhr-model", required=True, type=Path,
                        help="Path to assets/mhr_model.pt (a file, not the assets directory)")
    args = parser.parse_args()

    try:
        with contextlib.redirect_stdout(sys.stderr):
            estimator = _load_estimator(args.checkpoint.resolve(), args.mhr_model.resolve())
    except Exception as exc:
        _reply({"ready": False, "error": str(exc)[:1000]})
        return 2

    _reply({"ready": True, "provider": "sam-3d-body", "expression_coefficients": 72,
            "coefficient_domain": "mhr_signed", "input": "base64-image-frames",
            "bbox": "optional_xyxy_pixels"})
    last_frame_id = -1
    while True:
        raw, too_large = _read_bounded_line(sys.stdin.buffer)
        if raw is None:
            if too_large:
                _reply({"ok": False, "error": "request exceeds the 7 MiB line limit"})
                continue
            break
        try:
            request = json.loads(raw.decode("utf-8"))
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
        except (UnicodeDecodeError, json.JSONDecodeError, ValueError, TypeError) as exc:
            _reply({"ok": False, "error": str(exc)[:1000]})
        except Exception as exc:
            _reply({"ok": False, "error": f"inference failed: {str(exc)[:900]}"})
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
