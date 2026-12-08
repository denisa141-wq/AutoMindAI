#!/usr/bin/env python3
"""Extract a stable semantic morph-target manifest from a glTF 2.0 GLB.

Qt Quick 3D binds MorphTarget objects by list position, not by target name.
This manifest preserves the exported names and indices so runtime bindings can
be generated and validated without relying on Balsam's generated identifiers.
"""
from __future__ import annotations

import argparse
import json
import struct
from pathlib import Path
from typing import Any

GLB_MAGIC = b"glTF"
JSON_CHUNK = 0x4E4F534A
MAX_QT_QUICK3D_MORPH_TARGETS = 8


def read_glb_json(path: Path) -> dict[str, Any]:
    data = path.read_bytes()
    if len(data) < 20:
        raise ValueError("GLB is shorter than its 12-byte header and JSON chunk header")
    magic, version, total_length = struct.unpack_from("<4sII", data, 0)
    if magic != GLB_MAGIC:
        raise ValueError("Input is not a GLB file")
    if version != 2:
        raise ValueError(f"Unsupported GLB version: {version}")
    if total_length != len(data):
        raise ValueError(f"GLB length mismatch: header={total_length}, actual={len(data)}")

    chunk_length, chunk_type = struct.unpack_from("<II", data, 12)
    if chunk_type != JSON_CHUNK:
        raise ValueError("The first GLB chunk must be JSON")
    end = 20 + chunk_length
    if end > len(data):
        raise ValueError("JSON chunk extends beyond the GLB payload")
    try:
        document = json.loads(data[20:end].decode("utf-8").rstrip(" \\t\\r\\n\\0"))
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise ValueError(f"Invalid GLB JSON chunk: {exc}") from exc
    if not isinstance(document, dict):
        raise ValueError("GLB JSON root must be an object")
    return document


def build_manifest(document: dict[str, Any]) -> dict[str, Any]:
    meshes = document.get("meshes", [])
    if not isinstance(meshes, list):
        raise ValueError("glTF meshes must be an array")

    entries = []
    for mesh_index, mesh in enumerate(meshes):
        if not isinstance(mesh, dict):
            raise ValueError(f"Mesh {mesh_index} must be an object")
        extras = mesh.get("extras") or {}
        names = extras.get("targetNames", [])
        if not isinstance(names, list) or not all(isinstance(name, str) and name for name in names):
            raise ValueError(f"Mesh {mesh_index} has invalid extras.targetNames")
        if len(names) > MAX_QT_QUICK3D_MORPH_TARGETS:
            raise ValueError(
                f"Mesh {mesh_index} ({mesh.get('name', 'unnamed')}) has {len(names)} "
                f"morph targets; Qt Quick 3D limit is {MAX_QT_QUICK3D_MORPH_TARGETS}"
            )
        if len(names) != len(set(names)):
            raise ValueError(f"Mesh {mesh_index} contains duplicate morph target names")

        # glTF stores target names in mesh.extras.targetNames in the same order
        # as primitive.targets. Reject inconsistent primitive layouts.
        primitives = mesh.get("primitives", [])
        for primitive_index, primitive in enumerate(primitives):
            targets = primitive.get("targets", [])
            if len(targets) != len(names):
                raise ValueError(
                    f"Mesh {mesh_index} primitive {primitive_index} has "
                    f"{len(targets)} targets but {len(names)} target names"
                )
        entries.append({
            "mesh_index": mesh_index,
            "mesh_name": mesh.get("name", f"mesh_{mesh_index}"),
            "targets": [{"index": index, "name": name} for index, name in enumerate(names)],
        })

    return {
        "schema_version": 1,
        "source_format": "glTF 2.0 GLB",
        "binding_rule": "MorphTarget list order matches target index; names are semantic metadata",
        "meshes": entries,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", required=True, type=Path, help="Input GLB")
    parser.add_argument("--output", required=True, type=Path, help="Output JSON manifest")
    args = parser.parse_args()
    manifest = build_manifest(read_glb_json(args.input))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\\n", encoding="utf-8")
    print(f"Wrote semantic morph manifest: {args.output}")
    print(f"Meshes: {len(manifest['meshes'])}; morph targets: "
          f"{sum(len(mesh['targets']) for mesh in manifest['meshes'])}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
