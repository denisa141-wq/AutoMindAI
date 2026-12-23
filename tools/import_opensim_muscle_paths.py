#!/usr/bin/env python3
"""Extract OpenSim muscle-tendon path metadata without converting coordinates.

Reference-only importer: output is not an MHR calibration file and cannot
enable runtime deformation.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import math
import xml.etree.ElementTree as ET
from pathlib import Path

MUSCLE_TYPES = {
    "Millard2012EquilibriumMuscle", "Thelen2003Muscle",
    "DeGrooteFregly2016Muscle", "Schutte1993Muscle", "RigidTendonMuscle",
}
POINT_TYPES = {"PathPoint", "MovingPathPoint", "ConditionalPathPoint"}


def local(tag: str) -> str:
    return tag.rsplit("}", 1)[-1]


def descendant_text(node: ET.Element, names: set[str]) -> str | None:
    for child in node.iter():
        if child is not node and local(child.tag) in names and child.text and child.text.strip():
            return child.text.strip()
    return None


def parse_vec3(raw: str | None, context: str) -> list[float] | None:
    if raw is None:
        return None
    parts = raw.split()
    if len(parts) != 3:
        raise ValueError(f"{context}: expected 3 coordinate values, got {len(parts)}")
    values = [float(part) for part in parts]
    if not all(math.isfinite(value) for value in values):
        raise ValueError(f"{context}: non-finite coordinate")
    return values


def extract(model_path: Path) -> dict:
    raw = model_path.read_bytes()
    root = ET.fromstring(raw)
    model = next((item for item in root.iter() if local(item.tag) == "Model"), None)
    if model is None:
        raise ValueError("OpenSim document has no Model element")
    units = descendant_text(model, {"length_units"}) or "unspecified"
    muscles = []
    for node in model.iter():
        component_type = local(node.tag)
        if component_type not in MUSCLE_TYPES or not node.attrib.get("name"):
            continue
        geometry = next((item for item in node.iter() if local(item.tag) == "GeometryPath"), None)
        if geometry is None:
            continue
        points = []
        for point in geometry.iter():
            point_type = local(point.tag)
            if point_type not in POINT_TYPES:
                continue
            name = point.attrib.get("name") or f"point_{len(points)}"
            points.append({
                "name": name,
                "point_type": point_type,
                "parent_frame": descendant_text(point, {"socket_parent_frame", "body"}),
                "location_source_units": parse_vec3(
                    descendant_text(point, {"location"}), f"{node.attrib['name']}/{name}"
                ),
                "coordinate_status": "SOURCE_FRAME_UNTRANSFORMED",
            })
        wraps = []
        for wrap in geometry.iter():
            if local(wrap.tag) == "PathWrap":
                reference = descendant_text(wrap, {"socket_wrap_object", "wrap_object"})
                if reference:
                    wraps.append(reference)
        if len(points) < 2:
            raise ValueError(f"{node.attrib['name']}: expected at least two path points")
        muscles.append({
            "id": node.attrib["name"],
            "opensim_component_type": component_type,
            "path_points": points,
            "wrap_object_refs": sorted(set(wraps)),
            "mapping_to_automindai": "UNMAPPED_REQUIRES_ANATOMICAL_REVIEW",
        })
    if not muscles:
        raise ValueError("No supported muscle GeometryPath components found")
    names = [item["id"] for item in muscles]
    if len(names) != len(set(names)):
        raise ValueError("Duplicate muscle component names in source model")
    return {
        "schema_version": 1,
        "source": {
            "project": "OpenSim",
            "model_name": model.attrib.get("name", "unknown"),
            "source_file": model_path.name,
            "source_sha256": hashlib.sha256(raw).hexdigest(),
            "source_length_units": units,
            "source_reference": "https://github.com/opensim-org/opensim-models",
            "license_note": "Verify the exact source model credits/license before redistribution.",
        },
        "target": {
            "rig": "Meta MHR v1.0.1 LOD0",
            "bone_count": 126,
            "coordinate_conversion": "NOT_PERFORMED",
            "runtime_deformation_enabled": False,
        },
        "status": "REFERENCE_PATH_INVENTORY_ONLY",
        "muscle_count": len(muscles),
        "muscles": sorted(muscles, key=lambda item: item["id"]),
        "safety": [
            "OpenSim points remain in their original parent frames and units.",
            "No automatic name-to-bone mapping or coordinate projection is performed.",
            "Moving/conditional path behavior requires OpenSim evaluation; static locations are not a full motion solution.",
            "This inventory is not a calibrated attachment set and cannot enable M9/M10 runtime deformation.",
        ],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--model", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    data = extract(args.model)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"PASS: extracted {data['muscle_count']} OpenSim paths; coordinate conversion=NOT_PERFORMED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
