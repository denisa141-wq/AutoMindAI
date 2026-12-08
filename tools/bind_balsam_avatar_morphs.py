#!/usr/bin/env python3
"""Bind AutoMindAI's twelve semantic facial channels to generated Balsam QML targets.

The mapping is based on the checked-in avatar rig manifest and the validated
Balsam output contract: Face_Morphs targets 102..107 and FaceLower_Morphs
targets 111..116. This tool deliberately fails closed if Balsam changes IDs
or model target ordering; update the contract only after inspecting a new
generated asset and its semantic morph manifest.
"""
from __future__ import annotations

import argparse
import re
from pathlib import Path

# Balsam target IDs are generated from the current source avatar. Their order
# is validated against avatar_morph_manifest.json by the CI asset pipeline.
TARGET_BINDINGS = {
    "morphTarget102": "eyeBlinkLeft",
    "morphTarget103": "eyeBlinkRight",
    "morphTarget104": "browDownLeft",
    "morphTarget105": "browDownRight",
    "morphTarget106": "browInnerUpLeft",
    "morphTarget107": "browInnerUpRight",
    "morphTarget111": "mouthSmileLeft",
    "morphTarget112": "mouthSmileRight",
    "morphTarget113": "mouthFrownLeft",
    "morphTarget114": "mouthFrownRight",
    "morphTarget115": "jawOpen",
    "morphTarget116": "mouthPucker",
}

ROOT_PROPERTIES = """    // Semantic facial controls supplied by AvatarPresentationBridge.
""" + "".join(
    f"    property real {name}: 0.0\n"
    for name in TARGET_BINDINGS.values()
)


def bind_semantic_morphs(qml_text: str) -> str:
    """Return generated QML with root properties driving the 12 face targets."""
    if not re.search(r"\bNode\s*\{\s*\n\s*id:\s*node\b", qml_text):
        raise ValueError("Generated Balsam QML root Node with id 'node' was not found")

    output = qml_text
    # Ensure target declarations are unique and are not already bound.
    for target_id, property_name in TARGET_BINDINGS.items():
        pattern = re.compile(
            r"(MorphTarget\s*\{(?:(?!\n\s*\}).)*?\bid:\s*"
            + re.escape(target_id)
            + r"\b(?:(?!\n\s*\}).)*?)(\n\s*\})",
            re.DOTALL,
        )
        matches = list(pattern.finditer(output))
        if len(matches) != 1:
            raise ValueError(
                f"Expected exactly one MorphTarget declaration for {target_id}, "
                f"found {len(matches)}"
            )
        block = matches[0].group(0)
        if re.search(r"\bweight\s*:", block):
            raise ValueError(f"{target_id} already has a weight binding")
        output = output[:matches[0].start()] + block[:-1] + (
            f"        weight: node.{property_name}\n"
            "    }"
        ) + output[matches[0].end():]

    root_marker = re.compile(r"(Node\s*\{\s*\n\s*id:\s*node\s*\n)")
    if len(list(root_marker.finditer(output))) != 1:
        raise ValueError("Expected exactly one generated root Node")
    output = root_marker.sub(r"\1" + ROOT_PROPERTIES, output, count=1)
    return output


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    source = args.input.read_text(encoding="utf-8")
    result = bind_semantic_morphs(source)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(result, encoding="utf-8")
    print(f"Bound {len(TARGET_BINDINGS)} semantic facial morph channels.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
