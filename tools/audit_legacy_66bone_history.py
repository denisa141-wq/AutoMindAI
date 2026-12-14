#!/usr/bin/env python3
"""Read-only inventory of historical Git blobs that may contain the retired 66-bone rig.

This tool never rewrites refs, deletes files, or modifies the repository.
It reports candidate paths and blob IDs for human review before any history rewrite.
"""
from __future__ import annotations

import json
import re
import subprocess
from collections import defaultdict
from pathlib import Path

PATTERNS = {
    "explicit_66bone_identifier": re.compile(rb"\b(?:66[\s_-]*bone|bone[\s_-]*66)\b", re.I),
    "legacy_66_bone_phrase": re.compile(rb"\blegacy\b.{0,100}\b66\b|\b66\b.{0,100}\blegacy\b", re.I | re.S),
    "old_66_bone_skeleton": re.compile(rb"\b(?:old|former|retired)\b.{0,100}\b(?:66[\s_-]*bone|skeleton|rig)\b", re.I | re.S),
}
MAX_PATHS_PER_BLOB = 100

def git(*args: str) -> bytes:
    return subprocess.run(
        ["git", *args], check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE
    ).stdout

def main() -> int:
    rev_objects = git("rev-list", "--objects", "--all").decode("utf-8", "replace").splitlines()
    paths_by_oid: dict[str, set[str]] = defaultdict(set)
    for line in rev_objects:
        parts = line.split(" ", 1)
        oid = parts[0]
        path = parts[1] if len(parts) == 2 else "(unpathed-object)"
        paths_by_oid[oid].add(path)

    candidates = []
    proc = subprocess.Popen(
        ["git", "cat-file", "--batch"],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
    )
    assert proc.stdin is not None and proc.stdout is not None
    try:
        for oid in sorted(paths_by_oid):
            proc.stdin.write((oid + "\n").encode())
            proc.stdin.flush()
            header = proc.stdout.readline().decode("ascii", "replace").strip()
            fields = header.split()
            if len(fields) != 3:
                raise RuntimeError(f"Unexpected git cat-file header for {oid}: {header!r}")
            object_type = fields[1]
            size = int(fields[2])
            data = proc.stdout.read(size)
            if len(data) != size:
                raise RuntimeError(f"Truncated Git object {oid}: expected {size}, got {len(data)}")
            if proc.stdout.read(1) != b"\n":
                raise RuntimeError(f"Missing Git object delimiter for {oid}")
            if object_type != "blob" or b"\x00" in data:
                continue
            matched = [name for name, pattern in PATTERNS.items() if pattern.search(data)]
            if matched:
                candidates.append({
                    "blob": oid,
                    "matched_rules": matched,
                    "paths": sorted(paths_by_oid[oid])[:MAX_PATHS_PER_BLOB],
                    "path_count": len(paths_by_oid[oid]),
                    "bytes": size,
                })
    finally:
        proc.stdin.close()
        proc.wait(timeout=30)

    report = {
        "status": "READ_ONLY_INVENTORY_COMPLETE",
        "scope": "all fetched local refs (remote branches and tags)",
        "objects_with_paths_scanned": len(paths_by_oid),
        "candidate_blob_count": len(candidates),
        "candidates": candidates,
        "safety": {
            "history_rewritten": False,
            "refs_updated": False,
            "files_deleted": False,
            "manual_review_required": True,
        },
        "limitations": [
            "This is a candidate inventory, not proof that every match is the retired rig.",
            "Binary blobs are skipped.",
            "Reported paths are representative paths from Git's object listing, not a complete path history for every blob.",
            "Unfetched forks, external clones, GitHub caches, and hidden platform refs are outside this repository scan.",
            "A later rewrite must preserve canonical MHR-126 assets, rig metadata, facial systems, muscles, tendons, and unrelated application code.",
        ],
    }
    output = Path("legacy-66bone-history-audit.json")
    output.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(json.dumps({
        key: report[key]
        for key in ("status", "objects_with_paths_scanned", "candidate_blob_count", "safety")
    }, indent=2))
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
