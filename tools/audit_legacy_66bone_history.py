#!/usr/bin/env python3
"""Read-only inventory of legacy skeleton references and binary avatar assets in Git history.

This tool never rewrites refs, deletes files, or modifies the repository.
It reports candidate paths and blob IDs for human review before any history rewrite.
"""
from __future__ import annotations

import json
import re
import struct
import subprocess
from collections import defaultdict
from pathlib import Path

PATTERNS = {
    "explicit_66bone_identifier": re.compile(rb"\b(?:66[\s_-]*bone|bone[\s_-]*66)\b", re.I),
    "legacy_66_bone_phrase": re.compile(rb"\blegacy\b.{0,100}\b66\b|\b66\b.{0,100}\blegacy\b", re.I | re.S),
    "old_66_bone_skeleton": re.compile(rb"\b(?:old|former|retired)\b.{0,100}\b(?:66[\s_-]*bone|skeleton|rig)\b", re.I | re.S),
}
BINARY_ASSET_SUFFIXES = {".glb", ".gltf", ".fbx", ".blend", ".usd", ".usdz"}
AUDIT_TOOL_PATHS = {
    "tools/audit_legacy_66bone_history.py",
    "tests/test_legacy_66bone_history_audit.py",
    "tests/test_legacy_history_purge_workflow.py",
    ".github/workflows/purge-legacy-66bone-history.yml",
    ".github/workflows/legacy-66bone-history-audit.yml",
}
MAX_PATHS_PER_BLOB = 100


def parse_glb_skins(data: bytes, oid: str, paths: list[str]) -> dict | None:
    if len(data) < 20 or data[:4] != b"glTF":
        return None
    magic, version, declared_length = struct.unpack_from("<4sII", data, 0)
    if version != 2 or declared_length != len(data):
        raise ValueError(f"Invalid GLB header for {oid}: version={version}, length={declared_length}")
    offset = 12
    document = None
    while offset + 8 <= len(data):
        chunk_length, chunk_type = struct.unpack_from("<I4s", data, offset)
        offset += 8
        end = offset + chunk_length
        if end > len(data):
            raise ValueError(f"Truncated GLB chunk in {oid}")
        chunk = data[offset:end]
        offset = end
        if chunk_type == b"JSON":
            document = json.loads(chunk.decode("utf-8").rstrip(" \t\r\n\0"))
            break
    if not isinstance(document, dict):
        raise ValueError(f"GLB JSON chunk missing for {oid}")
    nodes = document.get("nodes", [])
    skins = []
    for index, skin in enumerate(document.get("skins", [])):
        joints = skin.get("joints", [])
        names = [
            nodes[joint].get("name", f"node_{joint}")
            for joint in joints
            if isinstance(joint, int) and 0 <= joint < len(nodes)
        ]
        skins.append({
            "skin_index": index,
            "joint_count": len(joints),
            "joint_names": names,
            "classification": (
                "LEGACY_66_BONE_CANDIDATE" if len(joints) == 66
                else "CANONICAL_MHR_126" if len(joints) == 126
                else "OTHER_OR_UNCLASSIFIED"
            ),
        })
    return {
        "blob": oid,
        "paths": paths[:MAX_PATHS_PER_BLOB],
        "path_count": len(paths),
        "bytes": len(data),
        "asset_type": "glb",
        "skins": skins,
    }


def main() -> int:
    rev_objects = git("rev-list", "--objects", "--all").decode("utf-8", "replace").splitlines()
    paths_by_oid: dict[str, set[str]] = defaultdict(set)
    for line in rev_objects:
        parts = line.split(" ", 1)
        oid = parts[0]
        path = parts[1] if len(parts) == 2 else "(unpathed-object)"
        paths_by_oid[oid].add(path)

    candidates = []
    binary_assets = []
    glb_skeletons = []
    proc = subprocess.Popen(
        ["git", "cat-file", "--batch"],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
    )
    assert proc.stdin is not None and proc.stdout is not None
    try:
        for oid in sorted(paths_by_oid):
            paths = sorted(paths_by_oid[oid])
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
            if object_type != "blob":
                continue

            asset_paths = [
                path for path in paths
                if Path(path).suffix.lower() in BINARY_ASSET_SUFFIXES
            ]
            if asset_paths:
                binary_assets.append({
                    "blob": oid,
                    "paths": asset_paths[:MAX_PATHS_PER_BLOB],
                    "path_count": len(asset_paths),
                    "bytes": size,
                    "asset_type": Path(asset_paths[0]).suffix.lower().lstrip("."),
                })

            if data.startswith(b"glTF"):
                glb_report = parse_glb_skins(data, oid, paths)
                if glb_report is not None:
                    glb_skeletons.append(glb_report)
                continue

            if b"\x00" in data:
                continue
            if any(path in AUDIT_TOOL_PATHS for path in paths):
                continue
            matched = [name for name, pattern in PATTERNS.items() if pattern.search(data)]
            if matched:
                candidates.append({
                    "blob": oid,
                    "matched_rules": matched,
                    "paths": paths[:MAX_PATHS_PER_BLOB],
                    "path_count": len(paths),
                    "bytes": size,
                })
    finally:
        proc.stdin.close()
        proc.wait(timeout=30)

    legacy_glbs = [
        item for item in glb_skeletons
        if any(skin["classification"] == "LEGACY_66_BONE_CANDIDATE" for skin in item["skins"])
    ]
    report = {
        "status": "READ_ONLY_INVENTORY_COMPLETE",
        "scope": "all fetched local refs (remote branches and tags)",
        "objects_with_paths_scanned": len(paths_by_oid),
        "text_candidate_blob_count": len(candidates),
        "text_candidates": candidates,
        "binary_avatar_assets": binary_assets,
        "glb_skeleton_inventory": glb_skeletons,
        "legacy_66_bone_glb_candidate_count": len(legacy_glbs),
        "safety": {
            "history_rewritten": False,
            "refs_updated": False,
            "files_deleted": False,
            "manual_review_required": True,
        },
        "limitations": [
            "Text matches are candidates, not proof that a blob contains the retired rig.",
            "GLB skin joint counts are inspected structurally; FBX and Blender binary internals are inventoried by path but not decoded.",
            "Reported paths are the paths exposed by Git's object listing and may not enumerate every historical rename.",
            "Unfetched forks, external clones, GitHub caches, and hidden platform refs are outside this repository scan.",
            "A later rewrite must preserve canonical MHR-126 assets, rig metadata, facial systems, muscles, tendons, and unrelated application code.",
        ],
    }
    output = Path("legacy-66bone-history-audit.json")
    output.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(json.dumps({
        key: report[key]
        for key in (
            "status", "objects_with_paths_scanned", "text_candidate_blob_count",
            "binary_avatar_assets", "glb_skeleton_inventory",
            "legacy_66_bone_glb_candidate_count", "safety",
        )
    }, indent=2))
    return 0


def git(*args: str) -> bytes:
    return subprocess.run(
        ["git", *args], check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE
    ).stdout


if __name__ == "__main__":
    raise SystemExit(main())
