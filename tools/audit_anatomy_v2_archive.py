#!/usr/bin/env python3
"""Audit the user-supplied AutoMindAI anatomy-v2 ZIP without extracting or modifying it."""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import zipfile
from pathlib import PurePosixPath


def _unique(values, label, errors):
    if len(values) != len(set(values)):
        errors.append(f"{label}: duplicate identifiers")


def validate_payload(model: dict, obj_text: str) -> dict:
    errors: list[str] = []
    units = model.get("units", {})
    frame = model.get("frame", {})
    if units != {"length": "cm", "angle": "deg"}:
        errors.append(f"unexpected units: {units!r}")
    if not isinstance(frame, str) or "+Z up" not in frame or "-Y forward" not in frame:
        errors.append(f"unexpected coordinate frame: {frame!r}")

    bones = model.get("bones", [])
    joints = model.get("joints", [])
    muscles = model.get("muscles", [])
    tendons = model.get("tendons", [])
    bone_names = [x.get("name") for x in bones]
    joint_ids = [x.get("id") for x in joints]
    muscle_ids = [x.get("id") for x in muscles]
    tendon_ids = [x.get("id") for x in tendons]
    for values, label in ((bone_names, "bone names"), (joint_ids, "joint IDs"),
                          (muscle_ids, "muscle IDs"), (tendon_ids, "tendon IDs")):
        if any(not isinstance(v, str) or not v for v in values):
            errors.append(f"{label}: missing/invalid identifier")
        _unique(values, label, errors)

    bone_set, joint_set, muscle_set = set(bone_names), set(joint_ids), set(muscle_ids)
    for bone in bones:
        parent = bone.get("parent")
        if parent and parent not in bone_set:
            errors.append(f"bone {bone.get('name')}: unknown parent {parent}")
        for field in ("head", "tail"):
            v = bone.get(field)
            if not isinstance(v, list) or len(v) != 3 or not all(isinstance(n, (int, float)) for n in v):
                errors.append(f"bone {bone.get('name')}: invalid {field} vector")
    for joint in joints:
        for field in ("parent_bone", "child_bone"):
            value = joint.get(field)
            if value and value not in bone_set:
                errors.append(f"joint {joint.get('id')}: unknown {field} {value}")
    for muscle in muscles:
        for field in ("origin", "insertion"):
            point = muscle.get(field, {})
            if point.get("bone") not in bone_set:
                errors.append(f"muscle {muscle.get('id')}: unknown {field} bone")
            local = point.get("local")
            if not isinstance(local, list) or len(local) != 3 or not all(isinstance(n, (int, float)) for n in local):
                errors.append(f"muscle {muscle.get('id')}: invalid {field} local vector")
        for joint_id in muscle.get("crossed_joints", []):
            if joint_id not in joint_set:
                errors.append(f"muscle {muscle.get('id')}: unknown crossed joint {joint_id}")
    for tendon in tendons:
        if tendon.get("muscle") not in muscle_set:
            errors.append(f"tendon {tendon.get('id')}: unknown muscle")
        if tendon.get("bone") not in bone_set:
            errors.append(f"tendon {tendon.get('id')}: unknown bone")
        if tendon.get("end") not in {"origin", "insertion"}:
            errors.append(f"tendon {tendon.get('id')}: invalid end")

    obj_names = re.findall(r"^(?:o|g)\s+(.+)$", obj_text, re.MULTILINE)
    if len(obj_names) != len(set(obj_names)):
        errors.append("OBJ: duplicate object/group names")
    expected = set(muscle_ids) | set(tendon_ids)
    actual = set(obj_names)
    if expected != actual:
        errors.append(f"OBJ names mismatch: missing={len(expected-actual)}, extra={len(actual-expected)}")

    return {
        "status": "PASS" if not errors else "FAIL",
        "counts": {"bones": len(bones), "joints": len(joints), "muscles": len(muscles),
                   "tendons": len(tendons), "obj_objects": len(obj_names)},
        "units": units,
        "frame": frame,
        "issues_declared": len(model.get("issues", [])),
        "skipped_muscles": len(model.get("skipped_muscles", [])),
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
            "license_status": "FOUND_REQUIRES_REVIEW" if license_candidates else "NOT_FOUND",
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
            stream.write(rendered + "\\n")
    return 0 if report["status"] == "PASS" else 1


if __name__ == "__main__":
    raise SystemExit(main())
