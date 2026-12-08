#!/usr/bin/env python3
"""Convert the assistant GLB with Qt 6.8 Balsam and verify morph bindings."""
from __future__ import annotations

import argparse
import re
import subprocess
from pathlib import Path


def model_morph_target_count(qml_text: str, object_name: str) -> int:
    """Return the number of morph target bindings on a named generated Model."""
    marker = f'objectName: "{object_name}"'
    marker_index = qml_text.find(marker)
    if marker_index < 0:
        raise SystemExit(f"Balsam output is missing Model objectName {object_name!r}")
    model_start = qml_text.rfind("Model {", 0, marker_index)
    if model_start < 0:
        raise SystemExit(f"Cannot locate Model block for {object_name!r}")
    brace_start = qml_text.find("{", model_start)
    depth = 0
    model_end = None
    for index in range(brace_start, len(qml_text)):
        if qml_text[index] == "{":
            depth += 1
        elif qml_text[index] == "}":
            depth -= 1
            if depth == 0:
                model_end = index + 1
                break
    if model_end is None:
        raise SystemExit(f"Unclosed Model block for {object_name!r}")
    block = qml_text[model_start:model_end]
    match = re.search(r"\bmorphTargets\s*:\s*\[([^]]*)\]", block, re.DOTALL)
    if not match:
        raise SystemExit(f"Model {object_name!r} has no morphTargets binding")
    # Balsam may emit the first target as "morphTarget" (without a numeric
    # suffix), followed by morphTargetNNN identifiers. Count both forms.
    return len(re.findall(r"\bmorphTarget(?:\d+)?\b", match.group(1)))


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--balsam", required=True)
    parser.add_argument("--input", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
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

    qml_text = "\n".join(path.read_text(encoding="utf-8") for path in qml_files)
    morph_declarations = len(re.findall(r"\bMorphTarget\s*\{", qml_text))
    model_bindings = len(re.findall(r"\bmorphTargets\s*:", qml_text))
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

    # Qt Quick 3D 6.8 supports at most eight morph targets per Model.
    # The avatar generator therefore splits the face into two disjoint meshes.
    upper_count = model_morph_target_count(qml_text, "Face_Morphs")
    lower_count = model_morph_target_count(qml_text, "FaceLower_Morphs")
    print(f"Upper face morph bindings: {upper_count}")
    print(f"Lower face morph bindings: {lower_count}")
    if upper_count != 6 or lower_count != 6:
        raise SystemExit(
            "Expected six upper-face and six lower-face morph bindings; "
            f"found {upper_count} and {lower_count}"
        )
    if upper_count > 8 or lower_count > 8:
        raise SystemExit("A face Model exceeds the Qt Quick 3D eight-target limit")

    # Independent facial zones. Counts are exact so a missing or accidentally
    # duplicated control cannot silently pass the pipeline.
    expected_zones = {
        # Each lip has six articulation controls plus two unilateral smile controls.
        "UpperLip": 8,
        "LowerLip": 8,
        "Jaw_Morphs": 7,
        "Philtrum_Morphs": 4,
        "NoseTip_Morphs": 8,
        "NoseBridge_Morphs": 3,
        "EyeWhite.L": 5,
        "EyeWhite.R": 5,
        "UpperEyelid.L": 4,
        "UpperEyelid.R": 4,
        "LowerEyelid.L": 4,
        "LowerEyelid.R": 4,
        "Cheek_Morphs.L": 4,
        "Cheek_Morphs.R": 4,
    }
    for object_name, expected_count in expected_zones.items():
        count = model_morph_target_count(qml_text, object_name)
        print(f"{object_name} morph bindings: {count}")
        if count != expected_count:
            raise SystemExit(
                f"Expected {expected_count} morph bindings on {object_name!r}, found {count}"
            )
        if count > 8:
            raise SystemExit(
                f"Model {object_name!r} exceeds the Qt Quick 3D eight-target limit"
            )

    print("Qt Quick 3D Balsam facial-zone morph validation passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
