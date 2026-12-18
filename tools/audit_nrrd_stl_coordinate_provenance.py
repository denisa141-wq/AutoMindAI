#!/usr/bin/env python3
"""Fail-closed audit of NRRD coordinate metadata and STL geometry.

This tool does not guess an STL coordinate frame, apply transforms, or modify inputs.
It records the NRRD spatial fields and STL bounds so a later registration step can
be based on source evidence rather than a guessed unit scale or axis conversion.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import struct
from pathlib import Path


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def read_nrrd_header(path: Path) -> dict[str, str]:
    data = path.read_bytes()
    markers = [m for m in (b"\r\n\r\n", b"\n\n") if m in data]
    if not markers:
        raise ValueError("NRRD header terminator not found")
    marker = min(markers, key=lambda m: data.find(m))
    raw = data[: data.find(marker)].decode("ascii", errors="strict")
    if not raw.startswith("NRRD"):
        raise ValueError("File does not start with an NRRD magic header")
    fields: dict[str, str] = {}
    for line in raw.splitlines()[1:]:
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        if ":=" in line:
            key, value = line.split(":=", 1)
        elif ":" in line:
            key, value = line.split(":", 1)
        else:
            continue
        fields[key.strip().lower()] = value.strip()
    return fields


def parse_stl_bounds(path: Path) -> tuple[list[float], list[float], str, int]:
    data = path.read_bytes()
    if len(data) >= 84:
        count = struct.unpack_from("<I", data, 80)[0]
        if 84 + 50 * count == len(data):
            mins = [float("inf")] * 3
            maxs = [float("-inf")] * 3
            for i in range(count):
                base = 84 + i * 50 + 12
                for j in range(3):
                    vertex = struct.unpack_from("<3f", data, base + j * 12)
                    for axis in range(3):
                        mins[axis] = min(mins[axis], vertex[axis])
                        maxs[axis] = max(maxs[axis], vertex[axis])
            if count == 0:
                raise ValueError("STL contains zero triangles")
            return mins, maxs, "binary", count
    text = data.decode("ascii", errors="strict")
    vertices = re.findall(
        r"\bvertex\s+([-+0-9.eE]+)\s+([-+0-9.eE]+)\s+([-+0-9.eE]+)",
        text,
    )
    if not vertices:
        raise ValueError("Could not parse binary or ASCII STL vertices")
    points = [[float(v) for v in row] for row in vertices]
    mins = [min(p[a] for p in points) for a in range(3)]
    maxs = [max(p[a] for p in points) for a in range(3)]
    return mins, maxs, "ascii", len(points) // 3


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--nrrd", required=True, type=Path)
    parser.add_argument("--stl", required=True, type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument(
        "--stl-frame-evidence",
        help="Evidence-backed STL frame label; do not infer this from mesh appearance",
    )
    parser.add_argument(
        "--stl-unit-evidence",
        help="Evidence-backed STL unit (for example mm); do not infer from model size",
    )
    args = parser.parse_args()

    fields = read_nrrd_header(args.nrrd)
    minimum, maximum, encoding, triangles = parse_stl_bounds(args.stl)
    nrrd_spatial = {
        key: fields.get(key)
        for key in ("space", "space units", "space directions", "space origin", "measurement frame")
    }
    required_nrrd_fields = ("space", "space units", "space directions", "space origin")
    missing_nrrd = [key for key in required_nrrd_fields if nrrd_spatial[key] is None]
    missing_stl_evidence = []
    if not args.stl_frame_evidence:
        missing_stl_evidence.append("STL coordinate frame")
    if not args.stl_unit_evidence:
        missing_stl_evidence.append("STL unit")
    blocked = bool(missing_nrrd or missing_stl_evidence)

    report = {
        "schema": "automindai.nrrd_stl_coordinate_provenance.v1",
        "status": "BLOCKED_MISSING_SOURCE_FRAME_EVIDENCE" if blocked else "METADATA_CAPTURED_REQUIRES_GEOMETRIC_CROSSCHECK",
        "inputs": {
            "nrrd": str(args.nrrd),
            "nrrd_sha256": sha256(args.nrrd),
            "stl": str(args.stl),
            "stl_sha256": sha256(args.stl),
        },
        "nrrd_spatial_metadata": nrrd_spatial,
        "stl": {
            "encoding": encoding,
            "triangle_count": triangles,
            "bounds_min": minimum,
            "bounds_max": maximum,
            "coordinate_frame_evidence": args.stl_frame_evidence,
            "unit_evidence": args.stl_unit_evidence,
        },
        "missing_evidence": missing_nrrd + missing_stl_evidence,
        "transform_applied": False,
        "source_files_modified": False,
        "calibration_authorized": False,
        "ue56_editor_runtime": "SKIPPED_BY_USER",
        "safety": [
            "No unit scale is inferred from mesh dimensions.",
            "No RAS/LPS or handedness conversion is inferred.",
            "No origin alignment, registration, parenting, or mesh edit is performed.",
            "A complete metadata record is not proof of geometric correspondence; surface/landmark cross-check remains required.",
        ],
    }
    rendered = json.dumps(report, indent=2, ensure_ascii=False) + "\n"
    if args.output:
        args.output.write_text(rendered, encoding="utf-8")
    print(rendered, end="")
    return 2 if blocked else 0


if __name__ == "__main__":
    raise SystemExit(main())
