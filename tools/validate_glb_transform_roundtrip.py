#!/usr/bin/env python3
"""Compare authored GLB node-local transforms with Blender's imported local matrices."""
import argparse
import json
import math
from pathlib import Path

# glTF Y-up -> Blender Z-up: (x, y, z) -> (x, -z, y)
C = ((1.0, 0.0, 0.0, 0.0),
     (0.0, 0.0, -1.0, 0.0),
     (0.0, 1.0, 0.0, 0.0),
     (0.0, 0.0, 0.0, 1.0))


def mmul(a, b):
    return [[sum(a[r][k] * b[k][c] for k in range(4)) for c in range(4)] for r in range(4)]


def transpose(a):
    return [[a[c][r] for c in range(4)] for r in range(4)]


def authored_matrix(node):
    if node.get("matrix") is not None:
        values = node["matrix"]
        if not isinstance(values, list) or len(values) != 16:
            raise ValueError("GLB matrix must contain 16 values")
        return [[float(values[c * 4 + r]) for c in range(4)] for r in range(4)]
    # Explicit null values from some exporters have the same identity defaults as omitted TRS.
    t = node.get("translation")
    q = node.get("rotation")
    s = node.get("scale")
    t = [0.0, 0.0, 0.0] if t is None else t
    q = [0.0, 0.0, 0.0, 1.0] if q is None else q
    s = [1.0, 1.0, 1.0] if s is None else s
    if (not isinstance(t, (list, tuple)) or not isinstance(q, (list, tuple))
            or not isinstance(s, (list, tuple)) or len(t) != 3 or len(q) != 4 or len(s) != 3):
        raise ValueError("Invalid GLB TRS component length")
    if not all(math.isfinite(float(value)) for value in (*t, *q, *s)):
        raise ValueError("GLB TRS contains non-finite values")
    x, y, z, w = map(float, q)
    norm = math.sqrt(x*x + y*y + z*z + w*w)
    if not math.isfinite(norm) or norm <= 1e-12:
        raise ValueError("Invalid GLB quaternion")
    x, y, z, w = (v / norm for v in (x, y, z, w))
    sx, sy, sz = map(float, s)
    tx, ty, tz = map(float, t)
    r = [
        [1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)],
        [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)],
        [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)],
    ]
    out = [[r[i][j] * (sx, sy, sz)[j] for j in range(3)] + [0.0] for i in range(3)]
    out.append([0.0, 0.0, 0.0, 1.0])
    out[0][3], out[1][3], out[2][3] = tx, ty, tz
    return out


def authored_world_matrix(target):
    ancestors = target.get("ancestors_root_to_parent", [])
    if not isinstance(ancestors, list):
        raise ValueError("GLB ancestor chain must be an array")
    result = [[1.0 if r == c else 0.0 for c in range(4)] for r in range(4)]
    for ancestor in ancestors:
        if not isinstance(ancestor, dict):
            raise ValueError("GLB ancestor transform must be an object")
        result = mmul(result, authored_matrix(ancestor))
    node = target.get("node")
    if not isinstance(node, dict):
        raise ValueError("Missing authored GLB target node")
    return mmul(result, authored_matrix(node))

def compare_report(report, tolerance=2e-5):
    audit = report.get("source_glb_hierarchy_audit") or {}
    targets = audit.get("targets") or {}
    by_name = {str(item.get("name", "")).casefold(): item for item in report.get("mesh_objects", [])}
    results = {}
    for name in ("skull", "mandible"):
        source = (targets.get(name) or {}).get("node")
        imported = by_name.get(name)
        if not isinstance(source, dict) or not isinstance(imported, dict):
            raise ValueError("Missing source or imported transform for " + name)
        actual = (imported.get("transform_audit") or {}).get("matrix_local")
        if not isinstance(actual, list) or len(actual) != 4 or any(not isinstance(row, list) or len(row) != 4 for row in actual):
            raise ValueError("Missing Blender matrix_local for " + name)
        expected_glb = authored_matrix(source)
        expected_blender = mmul(mmul(C, expected_glb), transpose(C))
        actual = [[float(v) for v in row] for row in actual]
        delta = max(abs(expected_blender[r][c] - actual[r][c]) for r in range(4) for c in range(4))
        if not math.isfinite(delta) or delta > tolerance:
            raise ValueError("%s source/import transform mismatch: max_abs_delta=%g tolerance=%g" % (name, delta, tolerance))
        actual_world = (imported.get("transform_audit") or {}).get("matrix_world")
        if not isinstance(actual_world, list) or len(actual_world) != 4 or any(not isinstance(row, list) or len(row) != 4 for row in actual_world):
            raise ValueError("Missing Blender matrix_world for " + name)
        expected_world = mmul(mmul(C, authored_world_matrix(targets[name])), transpose(C))
        actual_world = [[float(v) for v in row] for row in actual_world]
        world_delta = max(abs(expected_world[r][c] - actual_world[r][c]) for r in range(4) for c in range(4))
        if not math.isfinite(world_delta) or world_delta > tolerance:
            raise ValueError("%s source/import world transform mismatch: max_abs_delta=%g tolerance=%g" % (name, world_delta, tolerance))
        results[name] = {
            "status": "PASS",
            "max_abs_local_matrix_delta": delta,
            "max_abs_world_matrix_delta": world_delta,
            "tolerance": tolerance,
            "local_comparison": "Blender matrix_local vs C * authored glTF local matrix * inverse(C)",
            "world_comparison": "Blender matrix_world vs C * authored glTF ancestor-chain world matrix * inverse(C)",
        }
    return {"status": "PASS", "coordinate_conversion": "glTF Y-up to Blender Z-up", "nodes": results}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--tolerance", type=float, default=2e-5)
    args = parser.parse_args()
    report = json.loads(args.report.read_text(encoding="utf-8"))
    result = compare_report(report, args.tolerance)
    report["source_import_transform_consistency"] = result
    args.report.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(result, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
