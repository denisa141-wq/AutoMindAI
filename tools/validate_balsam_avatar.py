#!/usr/bin/env python3
"""Convert the assistant GLB with Qt 6.8 Balsam and verify morph bindings.

This is an integration check for the exact Qt Quick 3D asset pipeline used by
the desktop application. It does not claim that facial deformations look
artistically correct; it verifies that Balsam exports controllable morphs.
"""
from __future__ import annotations

import argparse
import re
import subprocess
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--balsam", required=True, help="Path to the Qt 6.8 balsam executable")
    parser.add_argument("--input", required=True, type=Path, help="Input assistant GLB")
    parser.add_argument("--output", required=True, type=Path, help="Clean output directory")
    parser.add_argument("--expected-morphs", type=int, default=12)
    args = parser.parse_args()

    balsam = Path(args.balsam).resolve()
    source = args.input.resolve()
    output = args.output.resolve()
    if not balsam.is_file():
        raise SystemExit(f"Balsam executable not found: {balsam}")
    if not source.is_file():
        raise SystemExit(f"Assistant GLB not found: {source}")
    output.mkdir(parents=True, exist_ok=True)

    result = subprocess.run(
        [str(balsam), str(source)],
        cwd=output,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        check=False,
    )
    print(result.stdout)
    if result.returncode:
        raise SystemExit(f"Balsam failed with exit code {result.returncode}")

    qml_files = sorted(output.rglob("*.qml"))
    mesh_files = sorted(output.rglob("*.mesh"))
    if not qml_files:
        raise SystemExit("Balsam produced no QML component")
    if not mesh_files:
        raise SystemExit("Balsam produced no Qt Quick 3D mesh files")

    qml_text = "\\n".join(path.read_text(encoding="utf-8") for path in qml_files)
    morph_declarations = len(re.findall(r"\\bMorphTarget\\s*\\{", qml_text))
    model_bindings = len(re.findall(r"\\bmorphTargets\\s*:", qml_text))
    print(f"Generated QML components: {len(qml_files)}")
    print(f"Generated mesh files: {len(mesh_files)}")
    print(f"MorphTarget declarations: {morph_declarations}")
    print(f"Model morphTargets bindings: {model_bindings}")

    if morph_declarations < args.expected_morphs:
        raise SystemExit(
            f"Expected at least {args.expected_morphs} MorphTarget declarations, "
            f"found {morph_declarations}"
        )
    if model_bindings == 0:
        raise SystemExit("Generated QML does not bind MorphTarget objects to any Model")

    print("Qt Quick 3D Balsam morph pipeline validation passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
