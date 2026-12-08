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


def _blocks(text: str, type_name: str):
    cursor = 0
    token = re.compile(r"\b" + re.escape(type_name) + r"\s*\{")
    while match := token.search(text, cursor):
        opening = text.find("{", match.start(), match.end())
        end = _matching_brace(text, opening)
        yield match.start(), end, text[match.start():end]
        cursor = end


def _remove_baked_weight_animations(qml_text: str) -> str:
    ranges = []
    for start, end, block in _blocks(qml_text, "KeyframeGroup"):
        target = re.search(r"\btarget\s*:\s*(morphTarget\d+)\b", block)
        if target and target.group(1) in TARGET_BINDINGS and re.search(
            r'\bproperty\s*:\s*"weight"', block
        ):
            ranges.append((start, end))
    for start, end in reversed(ranges):
        qml_text = qml_text[:start] + qml_text[end:]
    return qml_text


def bind_semantic_morphs(qml_text: str) -> str:
    root = re.compile(r"\bNode\s*\{\s*\n\s*id:\s*node\b")
    roots = list(root.finditer(qml_text))
    if len(roots) != 1:
        raise ValueError("Expected exactly one generated root Node with id 'node'")

    output = qml_text
    for target_id, property_name in TARGET_BINDINGS.items():
        matches = [
            (start, end, block)
            for start, end, block in _blocks(output, "MorphTarget")
            if re.search(r"\bid\s*:\s*" + re.escape(target_id) + r"\b", block)
        ]
        if len(matches) != 1:
            raise ValueError(
                f"Expected exactly one MorphTarget declaration for {target_id}, found {len(matches)}"
            )
        start, end, block = matches[0]
        if re.search(r"\bweight\s*:", block):
            raise ValueError(f"{target_id} already has a weight binding")
        updated = block[:-1] + f"    weight: node.{property_name}\n}}"
        output = output[:start] + updated + output[end:]

    roots = list(root.finditer(output))
    if len(roots) != 1:
        raise ValueError("Expected exactly one generated root Node")
    line_end = output.find("\n", roots[0].end())
    if line_end < 0:
        raise ValueError("Generated root Node header is incomplete")
    output = output[:line_end + 1] + ROOT_PROPERTIES + output[line_end + 1:]
    return _remove_baked_weight_animations(output)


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
