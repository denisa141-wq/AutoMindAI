#!/usr/bin/env python3
"""Build a Qt Quick 3D rigged avatar component from the source GLB using Balsam."""
from __future__ import annotations

import argparse
import re
import shutil
import subprocess
from pathlib import Path

from bind_balsam_avatar_morphs import MORPH_PROPERTIES, NODE_PROPERTIES, bind_semantic_morphs


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--balsam", required=True, type=Path)
    parser.add_argument("--input", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()

    balsam, source, output = args.balsam.resolve(), args.input.resolve(), args.output.resolve()
    if not balsam.is_file():
        raise SystemExit(f"Balsam executable not found: {balsam}")
    if not source.is_file():
        raise SystemExit(f"Avatar GLB not found: {source}")
    if output.exists():
        shutil.rmtree(output)
    output.mkdir(parents=True)

    result = subprocess.run(
        [str(balsam), str(source)], cwd=output, text=True,
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=False,
    )
    print(result.stdout)
    if result.returncode:
        raise SystemExit(f"Balsam failed with exit code {result.returncode}")

    qml_files = list(output.rglob("*.qml"))
    mesh_files = list(output.rglob("*.mesh"))
    if len(qml_files) != 1:
        raise SystemExit(f"Expected one generated QML component, found {len(qml_files)}")
    if not mesh_files:
        raise SystemExit("Balsam produced no .mesh resources")

    qml_path = qml_files[0]
    bound = bind_semantic_morphs(qml_path.read_text(encoding="utf-8"))
    qml_path.write_text(bound, encoding="utf-8")

    for relative in (
        "meshes/face_MorphsMesh_mesh.mesh",
        "meshes/faceLower_MorphsMesh_mesh.mesh",
    ):
        if not (output / relative).is_file():
            raise SystemExit(f"Required facial mesh is missing: {relative}")
    for property_name in MORPH_PROPERTIES:
        if f"weight: node.{property_name}" not in bound:
            raise SystemExit(f"Semantic morph binding missing for {property_name}")
    for property_name in NODE_PROPERTIES:
        if not re.search(r"(?m)^\s*property\s+real\s+" + re.escape(property_name) + r"\s*:", bound):
            raise SystemExit(f"Eye-joint control property missing: {property_name}")
    for eye_id in ("eye_L", "eye_R"):
        if not re.search(r"target:\\s*" + re.escape(eye_id) + r"\\s*;\\s*property:\\s*\"eulerRotation\"", bound):
            raise SystemExit(f"Eye gaze binding missing for {eye_id}")
    print(f"Rigged avatar generated: {qml_path}")
    print(f"Mesh resources: {len(mesh_files)}; semantic morph bindings: {len(MORPH_PROPERTIES)}; eye-joint controls: {len(NODE_PROPERTIES)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
