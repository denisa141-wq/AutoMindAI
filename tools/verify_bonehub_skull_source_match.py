#!/usr/bin/env python3
"""Compare the user's skull STL pair with the pinned BoneHub female dataset files."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
AUDIT = ROOT / "assets" / "skull_reference_stl_audit.v1.json"
SOURCE = {
    "dataset": "BoneHub/visible-human-3d-models",
    "revision": "9cdfccf",
    "subject": "02_Female",
    "license": "CC-BY-4.0",
    "paths": {
        "SKULL_CRANIAL_MAXILLA.stl": "visible_human_3d_models/CT/Mesh/02_Female/SKULL/SKULL_CRANIAL_MAXILLA.stl",
        "SKULL_MANDIBLE.stl": "visible_human_3d_models/CT/Mesh/02_Female/SKULL/SKULL_MANDIBLE.stl",
    },
}

def identity(path: Path) -> dict:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return {"size_bytes": path.stat().st_size, "sha256": digest.hexdigest()}

def compare(expected: dict, candidate: dict) -> dict:
    return {
        "size_matches": expected["size_bytes"] == candidate["size_bytes"],
        "sha256_matches": expected["sha256"].lower() == candidate["sha256"].lower(),
        "expected": expected,
        "candidate": candidate,
    }

def build_report(candidates: dict[str, Path]) -> dict:
    audit = json.loads(AUDIT.read_text(encoding="utf-8"))
    expected = {item["name"]: item for item in audit["source_files"]}
    files = {}
    for name, path in candidates.items():
        if name not in expected or name not in SOURCE["paths"]:
            raise ValueError(f"Unexpected skull source file: {name}")
        files[name] = compare(expected[name], identity(path))
    matched = len(files) == 2 and all(
        item["size_matches"] and item["sha256_matches"] for item in files.values()
    )
    return {
        "schema": "automindai.bonehub_skull_source_match",
        "schema_version": 1,
        "status": "SOURCE_MATCH_CONFIRMED" if matched else "SOURCE_MATCH_NOT_CONFIRMED",
        "source": SOURCE,
        "files": files,
        "license_assignment_to_user_files": "CONFIRMED_CC_BY_4_0" if matched else "PENDING_EXACT_BYTE_MATCH",
        "note": (
            "Exact SHA-256 and size match confirms these files are byte-identical to the pinned BoneHub release."
            if matched else
            "A filename/path resemblance is not enough. Keep provenance and license unconfirmed until exact byte identity is established."
        ),
    }

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cranial", type=Path, required=True)
    parser.add_argument("--mandible", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    report = build_report({
        "SKULL_CRANIAL_MAXILLA.stl": args.cranial,
        "SKULL_MANDIBLE.stl": args.mandible,
    })
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(json.dumps({"status": report["status"], "license": report["license_assignment_to_user_files"]}))
    print(report["note"])

if __name__ == "__main__":
    main()
