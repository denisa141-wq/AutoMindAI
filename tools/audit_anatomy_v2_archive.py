#!/usr/bin/env python3
"""Audit the user-supplied AutoMindAI anatomy-v2 ZIP without extracting or modifying it."""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import zipfile
from pathlib import PurePosixPath


def _unique(values, label, errors):
    valid = [value for value in values if isinstance(value, str) and value]
    if len(valid) != len(set(valid)):
        errors.append(f"{label}: duplicate identifiers")


def _vector(value):
    return (isinstance(value, list) and len(value) == 3
            and all(isinstance(n, (int, float)) and not isinstance(n, bool) and math.isfinite(n) for n in value))


def _obj_audit(text):
    names, vertices, faces = [], [], []
    errors = []
    for line_no, raw in enumerate(text.splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split()
        kind = parts[0]
        if kind in {"o", "g"}:
            if len(parts) < 2:
                errors.append(f"OBJ line {line_no}: empty object/group name")
            else:
                names.append(" ".join(parts[1:]))
        elif kind == "v":
            if len(parts) < 4:
                errors.append(f"OBJ line {line_no}: malformed vertex")
                continue
            try:
                xyz = [float(x) for x in parts[1:4]]
                if not all(math.isfinite(x) for x in xyz):
                    raise ValueError
                vertices.append(xyz)
            except ValueError:
                errors.append(f"OBJ line {line_no}: non-finite/non-numeric vertex")
        elif kind == "f":
            if len(parts) < 4:
                errors.append(f"OBJ line {line_no}: face has fewer than three vertices")
                continue
            for token in parts[1:]:
                try:
                    raw_index = int(token.split("/", 1)[0])
                    resolved = raw_index - 1 if raw_index > 0 else len(vertices) + raw_index
                    if raw_index == 0 or resolved < 0 or resolved >= len(vertices):
                        raise ValueError
                except ValueError:
                    errors.append(f"OBJ line {line_no}: invalid face vertex index {token!r}")
                    break
            faces.append(parts[1:])
    if len(names) != len(set(names)):
        errors.append("OBJ: duplicate object/group names")
    return {"names": names, "vertex_count": len(vertices), "face_count": len(faces), "errors": errors}


def validate_payload(model: dict, obj_text: str) -> dict:
    errors: list[str] = []
    if not isinstance(model, dict):
        return {"status": "FAIL", "errors": ["model root must be an object"]}
    units = model.get("units", {})
    frame = model.get("frame", "")
    if units != {"length": "cm", "angle": "deg"}:
        errors.append(f"unexpected units: {units!r}")
    if not isinstance(frame, str) or "+Z up" not in frame or "-Y forward" not in frame:
        errors.append(f"unexpected coordinate frame: {frame!r}")

    collections = {}
    for key in ("bones", "joints", "muscles", "tendons"):
        value = model.get(key, [])
        if not isinstance(value, list):
            errors.append(f"{key}: expected an array")
            value = []
        invalid_records = sum(not isinstance(item, dict) for item in value)
        if invalid_records:
            errors.append(f"{key}: {invalid_records} record(s) are not objects")
        collections[key] = [item for item in value if isinstance(item, dict)]
    bones = collections["bones"]
    joints = collections["joints"]
    muscles = collections["muscles"]
    tendons = collections["tendons"]
    bone_names = [x.get("name") for x in bones]
    joint_ids = [x.get("id") for x in joints]
    muscle_ids = [x.get("id") for x in muscles]
    tendon_ids = [x.get("id") for x in tendons]
    for values, label in ((bone_names, "bone names"), (joint_ids, "joint IDs"),
                          (muscle_ids, "muscle IDs"), (tendon_ids, "tendon IDs")):
        if any(not isinstance(v, str) or not v for v in values):
            errors.append(f"{label}: missing/invalid identifier")
        _unique(values, label, errors)

    bone_set = {value for value in bone_names if isinstance(value, str) and value}
    joint_set = {value for value in joint_ids if isinstance(value, str) and value}
    muscle_set = {value for value in muscle_ids if isinstance(value, str) and value}
    roots = []
    parent_map = {}
    zero_length = []
    for bone in bones:
        name = bone.get("name")
        parent = bone.get("parent")
        if isinstance(name, str) and name:
            parent_map[name] = parent if isinstance(parent, str) and parent else None
        if parent is None or parent == "":
            roots.append(name)
        elif not isinstance(parent, str) or parent not in bone_set:
            errors.append(f"bone {name}: unknown/invalid parent {parent}")
        head, tail = bone.get("head"), bone.get("tail")
        if not _vector(head):
            errors.append(f"bone {name}: invalid/non-finite head vector")
        if not _vector(tail):
            errors.append(f"bone {name}: invalid/non-finite tail vector")
        if _vector(head) and _vector(tail):
            length = math.dist(head, tail)
            if length <= 1e-9:
                zero_length.append(name)
    if len(roots) != 1:
        errors.append(f"bone hierarchy: expected one root, found {len(roots)}")
    for start in parent_map:
        seen, current = set(), start
        while current and current in parent_map:
            if current in seen:
                errors.append(f"bone hierarchy: parent cycle through {current}")
                break
            seen.add(current)
            current = parent_map[current]
    if zero_length:
        errors.append(f"zero-length bones: {zero_length}")

    for joint in joints:
        for field in ("parent_bone", "child_bone"):
            value = joint.get(field)
            if not isinstance(value, str) or value not in bone_set:
                errors.append(f"joint {joint.get('id')}: unknown/invalid {field} {value}")
        if not _vector(joint.get("center")):
            errors.append(f"joint {joint.get('id')}: invalid/non-finite center vector")
    for muscle in muscles:
        for field in ("origin", "insertion"):
            point = muscle.get(field, {})
            if not isinstance(point, dict):
                errors.append(f"muscle {muscle.get('id')}: {field} must be an object")
                point = {}
            point_bone = point.get("bone")
            if not isinstance(point_bone, str) or not point_bone:
                errors.append(f"muscle {muscle.get('id')}: invalid {field} bone")
            elif point_bone not in bone_set:
                errors.append(f"muscle {muscle.get('id')}: unknown {field} bone {point_bone}")
            if not _vector(point.get("local")):
                errors.append(f"muscle {muscle.get('id')}: invalid/non-finite {field} local vector")
        crossed_joints = muscle.get("crossed_joints", [])
        if not isinstance(crossed_joints, list):
            errors.append(f"muscle {muscle.get('id')}: crossed_joints must be an array")
            crossed_joints = []
        for joint_id in crossed_joints:
            if not isinstance(joint_id, str) or joint_id not in joint_set:
                errors.append(f"muscle {muscle.get('id')}: unknown crossed joint {joint_id}")
        rest = muscle.get("rest_length")
        if not isinstance(rest, (int, float)) or isinstance(rest, bool) or not math.isfinite(rest) or rest <= 0:
            errors.append(f"muscle {muscle.get('id')}: invalid rest_length")
    for tendon in tendons:
        tendon_muscle = tendon.get("muscle")
        tendon_bone = tendon.get("bone")
        tendon_end = tendon.get("end")
        if not isinstance(tendon_muscle, str) or tendon_muscle not in muscle_set:
            errors.append(f"tendon {tendon.get('id')}: unknown/invalid muscle")
        if not isinstance(tendon_bone, str) or tendon_bone not in bone_set:
            errors.append(f"tendon {tendon.get('id')}: unknown/invalid bone")
        if not isinstance(tendon_end, str) or tendon_end not in {"origin", "insertion"}:
            errors.append(f"tendon {tendon.get('id')}: invalid end")
        length = tendon.get("rest_length")
        if not isinstance(length, (int, float)) or isinstance(length, bool) or not math.isfinite(length) or length <= 0:
            errors.append(f"tendon {tendon.get('id')}: invalid rest_length")

    obj = _obj_audit(obj_text)
    errors.extend(obj["errors"])
    tendon_set = {value for value in tendon_ids if isinstance(value, str) and value}
    expected = muscle_set | tendon_set
    actual = set(obj["names"])
    if expected != actual:
        errors.append(f"OBJ names mismatch: missing={len(expected-actual)}, extra={len(actual-expected)}")

    return {
        "status": "PASS" if not errors else "FAIL",
        "counts": {"bones": len(bones), "joints": len(joints), "muscles": len(muscles),
                   "tendons": len(tendons), "obj_objects": len(obj["names"]),
                   "obj_vertices": obj["vertex_count"], "obj_faces": obj["face_count"]},
        "units": units,
        "frame": frame,
        "bone_roots": roots,
        "zero_length_bones": zero_length,
        "issues_declared": len(model.get("issues", [])) if isinstance(model.get("issues", []), list) else 0,
        "skipped_muscles": len(model.get("skipped_muscles", [])) if isinstance(model.get("skipped_muscles", []), list) else 0,
        "obj_names_match_catalog": expected == actual,
        "errors": errors,
    }


def audit_archive(path: str) -> dict:
    with zipfile.ZipFile(path) as archive:
        candidates = [n for n in archive.namelist() if n.endswith("/assets/anatomy_reference_model.json")]
        if len(candidates) != 1:
            raise ValueError(f"expected exactly one anatomy_reference_model.json, found {len(candidates)}")
        root = candidates[0].rsplit("assets/anatomy_reference_model.json", 1)[0]
        json_bytes = archive.read(candidates[0])
        model = json.loads(json_bytes)
        obj_path = root + "assets/anatomy/reference_muscle_proxies.obj"
        obj_text = archive.read(obj_path).decode("utf-8")
        license_candidates = [n for n in archive.namelist()
                              if PurePosixPath(n).name.lower() in
                              {"license", "license.txt", "license.md", "copying", "notice", "attribution.md"}]
        report = validate_payload(model, obj_text)
        report.update({
            "archive": path,
            "json_sha256": hashlib.sha256(json_bytes).hexdigest(),
            "obj_bytes": len(obj_text.encode("utf-8")),
            "license_files_found": license_candidates,
            "license_status": "FOUND_SCOPE_UNVERIFIED" if license_candidates else "NOT_FOUND",
            "license_scope_review_required": bool(license_candidates),
        })
        return report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", help="path to anatomy-v2 ZIP")
    parser.add_argument("--report", help="optional JSON report output path")
    args = parser.parse_args()
    report = audit_archive(args.archive)
    rendered = json.dumps(report, ensure_ascii=False, indent=2)
    print(rendered)
    if args.report:
        with open(args.report, "w", encoding="utf-8") as stream:
            stream.write(rendered + "\n")
    return 0 if report["status"] == "PASS" else 1


if __name__ == "__main__":
    raise SystemExit(main())
