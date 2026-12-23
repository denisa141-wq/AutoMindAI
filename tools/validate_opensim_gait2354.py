#!/usr/bin/env python3
"""Download and validate the official OpenSim Gait2354 reference model."""
from __future__ import annotations
import argparse
import json
import tempfile
import urllib.request
from pathlib import Path
from import_opensim_muscle_paths import extract

MODEL_URL = "https://raw.githubusercontent.com/opensim-org/opensim-models/master/Models/Gait2354_Simbody/gait2354_simbody.osim"
EXPECTED_MUSCLES = 54
EXPECTED_POINT_COUNTS = {"PathPoint": 150, "ConditionalPathPoint": 12, "MovingPathPoint": 4}


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp_dir:
        model_path = Path(temp_dir) / "gait2354_simbody.osim"
        request = urllib.request.Request(MODEL_URL, headers={"User-Agent": "AutoMindAI-reference-validator"})
        with urllib.request.urlopen(request, timeout=45) as response:
            payload = response.read()
        if len(payload) < 100_000:
            raise RuntimeError(f"Official model download is unexpectedly small: {len(payload)} bytes")
        model_path.write_bytes(payload)
        report = extract(model_path)
    if report["muscle_count"] != EXPECTED_MUSCLES:
        raise RuntimeError(f"Expected {EXPECTED_MUSCLES} muscles, got {report['muscle_count']}")
    if report["path_point_type_counts"] != EXPECTED_POINT_COUNTS:
        raise RuntimeError(f"Unexpected path point inventory: {report['path_point_type_counts']}")
    if report["source"]["source_length_units"] != "meters":
        raise RuntimeError("Expected source length units to be meters")
    if report["target"]["runtime_deformation_enabled"] or report["target"]["coordinate_conversion"] != "NOT_PERFORMED":
        raise RuntimeError("Unsafe target runtime/conversion state")
    report["validation"] = {
        "status": "PASS",
        "official_source_url": MODEL_URL,
        "download_bytes": len(payload),
        "expected_muscle_count": EXPECTED_MUSCLES,
        "expected_path_point_type_counts": EXPECTED_POINT_COUNTS,
        "coordinate_conversion": "NOT_PERFORMED",
    }
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"PASS: Gait2354 {report['muscle_count']} muscles; {report['path_point_type_counts']}; no MHR conversion")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
