#!/usr/bin/env python3
"""Bind semantic facial channels and remove conflicting baked weight animation."""
from __future__ import annotations

import argparse
import re
from pathlib import Path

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

ROOT_PROPERTIES = "    // Semantic facial controls supplied by AvatarPresentationBridge.\n" + "".join(
    f"    property real {name}: 0.0\n" for name in TARGET_BINDINGS.values()
)


def _matching_brace(text: str, opening: int) -> int:
    depth = 0
    for index in range(opening, len(text)):
        if text[index] == "{":
            depth += 1
        elif text[index] == "}":
            depth -= 1
            if depth == 0:
                return index + 1
    raise ValueError("Unclosed QML block")


def _remove_baked_weight_animations(qml_text: str) -> str:
    """Remove Balsam keyframe groups that would override live semantic weights."""
    ranges = []
    cursor = 0
    while True:
        start = qml_text.find("KeyframeGroup", cursor)
        if start < 0:
            break
        opening = qml_text.find("{", start)
        if opening < 0:
            raise ValueError("Malformed KeyframeGroup declaration")
        end = _matching_brace(qml_text, opening)
        block = qml_text[start:end]
        target = re.search(r"\btarget\s*:\s*(morphTarget\d+)\b", block)
        if target and target.group(1) in TARGET_BINDINGS and re.search(
            r'\bproperty\s*:\s*"weight"', block
        ):
            ranges.append((start, end))
        cursor = end
    for start, end in reversed(ranges):
        qml_text = qml_text[:start] + qml_text[end:]
    return qml_text


def bind_semantic_morphs(qml_text: str) -> str:
    if not re.search(r"\bNode\s*\{\s*\n\s*id:\s*node\b", qml_text):
        raise ValueError("Generated Balsam QML root Node with id 'node' was not found")

    output = qml_text
    for target_id, property_name in TARGET_BINDINGS.items():
        pattern = re.compile(
            r"(MorphTarget\s*\{(?:(?!\n\s*\}).)*?\bid:\s*"
            + re.escape(target_id)
            + r"\b(?:(?!\n\s*\}).*?)(\n\s*\})",
            re.DOTALL,
        )
        matches = list(pattern.finditer(output))
        if len(matches) != 1:
            raise ValueError(
                f"Expected exactly one MorphTarget declaration for {target_id}, found {len(matches)}"
            )
        block = matches[0].group(0)
        if re.search(r"\bweight\s*:", block):
            raise ValueError(f"{target_id} already has a weight binding")
        output = output[:matches[0].start()] + block[:-1] + (
            f"        weight: node.{property_name}\n    }}"
        ) + output[matches[0].end():]

    root_marker = re.compile(r"(Node\s*\{\s*\n\s*id:\s*node\s*\n)")
    if len(list(root_marker.finditer(output))) != 1:
        raise ValueError("Expected exactly one generated root Node")
    output = root_marker.sub(lambda match: match.group(1) + ROOT_PROPERTIES, output, count=1)
    output = _remove_baked_weight_animations(output)
    return output


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    result = bind_semantic_morphs(args.input.read_text(encoding="utf-8"))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(result, encoding="utf-8")
    print(f"Bound {len(TARGET_BINDINGS)} semantic facial morph channels; removed baked weight keyframes.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
