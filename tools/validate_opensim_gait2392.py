#!/usr/bin/env python3
"""Download and validate both official OpenSim Gait2392 muscle model variants."""
from __future__ import annotations
import argparse
import json
import tempfile
import urllib.request
from pathlib import Path
from import_opensim_muscle_paths import extract

BASE_URL = "https://raw.githubusercontent.com/opensim-org/opensim-models/master/Models/Gait2392_Simbody/"
MODELS = {
    "millard2012": {
        "filename": "gait2392_millard2012muscle.osim",
        "muscle_type": "Millard2012EquilibriumMuscle",
        "muscle_count": 92,
        "point_counts": {"PathPoint": 288, "ConditionalPathPoint": 26, "MovingPathPoint": 8},
    },
    "thelen2003": {
        "filename": "gait2392_thelen2003muscle.osim",
        "muscle_type": "Thelen2003Muscle",
        "muscle_count": 92,
        "point_counts": {"PathPoint": 288, "ConditionalPathPoint": 26, "MovingPathPoint": 8},
    },
}


def validate_variant(name: str, spec: dict, temp_dir: Path) -> dict:
    url = BASE_URL + spec["filename"]
    model_path = temp_dir / spec["filename"]
    request = urllib.request.Request(url, headers={"User-Agent": "AutoMindAI-reference-validator"})
    with urllib.request.urlopen(request, timeout=60) as response:
        payload = response.read()
    if len(payload) < 100_000:
        raise RuntimeError(f"{name}: downloaded model is unexpectedly small: {len(payload)} bytes")
    model_path.write_bytes(payload)
    report = extract(model_path)
    if report["muscle_count"] != spec["muscle_count"]:
        raise RuntimeError(f"{name}: expected {spec['muscle_count']} muscles, got {report['muscle_count']}")
    if report["path_point_type_counts"] != spec["point_counts"]:
        raise RuntimeError(f"{name}: unexpected path point inventory: {report['path_point_type_counts']}")
    component_types = {muscle["opensim_component_type"] for muscle in report["muscles"]}
    if component_types != {spec["muscle_type"]}:
        raise RuntimeError(f"{name}: unexpected muscle component types: {sorted(component_types)}")
    if report["source"]["source_length_units"] != "meters":
        raise RuntimeError(f"{name}: expected source length units to be meters")
    if report["target"]["runtime_deformation_enabled"] or report["target"]["coordinate_conversion"] != "NOT_PERFORMED":
        raise RuntimeError(f"{name}: unsafe target runtime/conversion state")
    report["validation"] = {
        "status": "PASS",
        "variant": name,
        "official_source_url": url,
        "download_bytes": len(payload),
        "expected_muscle_type": spec["muscle_type"],
        "expected_muscle_count": spec["muscle_count"],
        "expected_path_point_type_counts": spec["point_counts"],
        "coordinate_conversion": "NOT_PERFORMED",
    }
    return report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        temp_dir = Path(directory)
        variants = {
            name: validate_variant(name, spec, temp_dir)
            for name, spec in MODELS.items()
        }
    output = {
        "schema_version": 1,
        "status": "REFERENCE_PATH_INVENTORY_ONLY",
        "source_project": "OpenSim Gait2392",
        "variant_count": len(variants),
        "variants": variants,
        "safety": [
            "Millard2012 and Thelen2003 are separate model parameterizations; do not merge duplicate muscle names into one force model.",
            "All points remain in OpenSim parent frames and source units.",
            "No coordinate conversion, MHR bone mapping, surface projection, or runtime deformation is performed.",
            "Moving/conditional point definitions and PathWrap references are inventoried, not dynamically evaluated.",
            "MHR-126, bind pose, mesh and native Skin Weights are not modified.",
        ],
    }
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(output, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print("PASS: Gait2392 Millard2012 + Thelen2003; 92 muscles each; no MHR conversion")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
