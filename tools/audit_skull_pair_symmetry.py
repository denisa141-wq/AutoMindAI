#!/usr/bin/env python3
"""Measure candidate bilateral symmetry planes in the supplied skull STL pair.

This is a geometry-only diagnostic. It does not infer units, axis signs,
handedness, anatomical landmarks, articulation, or a corrective transform.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path

import numpy as np
from scipy.optimize import minimize_scalar
from scipy.spatial import cKDTree

ROOT = Path(__file__).resolve().parents[1]
AUDIT_PATH = ROOT / "assets" / "skull_reference_stl_audit.v1.json"
STL_DTYPE = np.dtype([
    ("normal", "<f4", (3,)),
    ("vertices", "<f4", (3, 3)),
    ("attribute", "<u2"),
], align=False)
SAMPLE_STRIDE_VERTICES = 100
AXIS_NAMES = ("X", "Y", "Z")


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def load_binary_stl(path: Path, expected: dict):
    if not path.is_file():
        raise FileNotFoundError(path)
    size = path.stat().st_size
    digest = sha256_file(path)
    if size != expected["size_bytes"] or digest != expected["sha256"]:
        raise ValueError(f"{path.name}: audited source identity mismatch")
    if size < 84 or (size - 84) % 50:
        raise ValueError(f"{path.name}: invalid binary STL byte length")
    with path.open("rb") as stream:
        header = stream.read(84)
    triangle_count = int.from_bytes(header[80:84], "little", signed=False)
    if triangle_count != expected["triangle_count"] or size != 84 + triangle_count * 50:
        raise ValueError(f"{path.name}: binary STL triangle count mismatch")
    data = np.memmap(path, dtype=STL_DTYPE, mode="r", offset=84, shape=(triangle_count,))
    vertices = data["vertices"].reshape(-1, 3)
    return data, vertices, {
        "size_bytes": size,
        "sha256": digest,
        "triangle_count": triangle_count,
    }


def finite_bounds(vertices, chunk_size=100000):
    low = np.full(3, np.inf, dtype=np.float64)
    high = np.full(3, -np.inf, dtype=np.float64)
    for start in range(0, len(vertices), chunk_size):
        block = np.asarray(vertices[start:start + chunk_size], dtype=np.float64)
        if not np.isfinite(block).all():
            raise ValueError("STL contains non-finite vertex coordinates")
        low = np.minimum(low, block.min(axis=0))
        high = np.maximum(high, block.max(axis=0))
    if not np.isfinite(low).all() or np.any(high <= low):
        raise ValueError("STL has invalid or zero-extent bounds")
    return low, high


def analyze_symmetry(vertices):
    low, high = finite_bounds(vertices)
    # Keep production sampling bounded, but do not undersample small meshes or
    # synthetic fixtures. Aim for at least 100 points whenever the source has them.
    stride = max(1, min(SAMPLE_STRIDE_VERTICES, len(vertices) // 100))
    sample = np.asarray(vertices[::stride], dtype=np.float64)
    if len(sample) < 100:
        raise ValueError("Insufficient STL vertices for symmetry analysis (minimum 100)")
    tree = cKDTree(sample)
    scores = {}
    for axis, axis_name in enumerate(AXIS_NAMES):
        axis_span = float(high[axis] - low[axis])
        lower = float(low[axis] + 0.2 * axis_span)
        upper = float(high[axis] - 0.2 * axis_span)

        def reflected_p90(plane_offset):
            reflected = sample.copy()
            reflected[:, axis] = 2.0 * plane_offset - reflected[:, axis]
            distances = tree.query(reflected, k=1, workers=-1)[0]
            return float(np.percentile(distances, 90))

        fit = minimize_scalar(
            reflected_p90,
            bounds=(lower, upper),
            method="bounded",
            options={"xatol": 0.01},
        )
        scores[axis_name] = {
            "candidate_plane_offset_raw_units": float(fit.x),
            "p90_nearest_reflection_error_raw_units": float(fit.fun),
            "optimization_success": bool(fit.success),
        }

    ranked = sorted(scores.items(), key=lambda item: item[1]["p90_nearest_reflection_error_raw_units"])
    best_name, best = ranked[0]
    second_error = ranked[1][1]["p90_nearest_reflection_error_raw_units"]
    best_error = best["p90_nearest_reflection_error_raw_units"]
    separation_ratio = (second_error / max(best_error, 1e-9))
    candidate = best_name if separation_ratio >= 1.5 else None
    return {
        "bounds_min_raw_units": low.tolist(),
        "bounds_max_raw_units": high.tolist(),
        "extents_raw_units": (high - low).tolist(),
        "sample_points": int(len(sample)),
        "sample_stride_vertices": int(stride),
        "axis_scores": scores,
        "best_axis_candidate": candidate,
        "best_to_second_error_ratio": float(separation_ratio),
        "interpretation": "GEOMETRIC_SYMMETRY_HEURISTIC_ONLY",
    }


def build_report(cranial_path: Path, mandible_path: Path):
    audit = json.loads(AUDIT_PATH.read_text(encoding="utf-8"))
    expected = {item["name"]: item for item in audit["source_files"]}
    paths = (cranial_path, mandible_path)
    rows = {}
    for path in paths:
        item = expected.get(path.name)
        if item is None:
            raise ValueError(f"{path.name}: no matching source entry in STL audit manifest")
        data, vertices, identity = load_binary_stl(path, item)
        try:
            rows[path.name] = {
                "file_identity": identity,
                **analyze_symmetry(vertices),
            }
        finally:
            del vertices
            del data

    cranial = rows[cranial_path.name]
    mandible = rows[mandible_path.name]
    cranial_axis = cranial["best_axis_candidate"]
    mandible_axis = mandible["best_axis_candidate"]
    shared_axis = cranial_axis if cranial_axis == mandible_axis else None
    plane_delta = None
    delta_ratio = None
    pair_status = "REVIEW_REQUIRED"
    if shared_axis:
        cranial_plane = cranial["axis_scores"][shared_axis]["candidate_plane_offset_raw_units"]
        mandible_plane = mandible["axis_scores"][shared_axis]["candidate_plane_offset_raw_units"]
        plane_delta = abs(cranial_plane - mandible_plane)
        min_span = min(
            cranial["extents_raw_units"][AXIS_NAMES.index(shared_axis)],
            mandible["extents_raw_units"][AXIS_NAMES.index(shared_axis)],
        )
        delta_ratio = plane_delta / min_span if min_span > 0 else None
        if delta_ratio is not None and delta_ratio <= 0.01:
            pair_status = "CONSISTENT_WITHIN_1_PERCENT_OF_SHARED_AXIS_EXTENT"

    return {
        "schema": "automindai.skull_pair_symmetry_diagnostic",
        "schema_version": 1,
        "status": "GEOMETRIC_SYMMETRY_CANDIDATE_ONLY",
        "source_audit_manifest": "assets/skull_reference_stl_audit.v1.json",
        "method": {
            "sampling": "deterministic vertex sampling from binary STL triangles",
            "fit": "minimize 90th percentile nearest-neighbour distance after reflection",
            "axes_tested": list(AXIS_NAMES),
            "axis_selection": "best axis accepted only if its p90 error is at least 1.5x lower than the next-best axis",
            "units": "UNKNOWN_RAW_SOURCE_UNITS",
        },
        "meshes": rows,
        "pair_comparison": {
            "shared_bilateral_axis_candidate": shared_axis,
            "midline_plane_delta_raw_units": plane_delta,
            "delta_over_smaller_axis_extent": delta_ratio,
            "status": pair_status,
        },
        "registration": {
            "transform_computed": False,
            "transform_applied": False,
            "scale_applied": False,
            "source_geometry_modified": False,
            "anatomical_landmarks_verified": False,
            "joint_articulation_verified": False,
        },
        "limitations": [
            "A symmetry score does not prove anatomical orientation or identify left versus right.",
            "The plane offset is in raw STL coordinate units; STL does not encode physical units.",
            "The analysis does not determine anterior/posterior direction, handedness, origin provenance, or TMJ landmarks.",
            "No registration or attachment transform is generated.",
        ],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cranial", type=Path, required=True)
    parser.add_argument("--mandible", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    report = build_report(args.cranial, args.mandible)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(json.dumps({
        "status": report["status"],
        "shared_bilateral_axis_candidate": report["pair_comparison"]["shared_bilateral_axis_candidate"],
        "midline_plane_delta_raw_units": report["pair_comparison"]["midline_plane_delta_raw_units"],
        "output": str(args.output),
    }, ensure_ascii=False))


if __name__ == "__main__":
    main()
