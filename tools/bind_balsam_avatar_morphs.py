#!/usr/bin/env python3
"""Bind semantic facial channels to Balsam-generated QML models.

The transformation is idempotent and uses stable object names for oral meshes.
It preserves unrelated keyframe groups and rejects ambiguous or conflicting
morph declarations rather than silently wiring the wrong control.
"""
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

NAMED_MODEL_BINDINGS = {
    "UpperLip": [
        "mouthSmileLeft", "mouthSmileRight", "upperLipRaiseLeft", "upperLipRaiseRight",
        "upperLipSneerLeft", "upperLipSneerRight", "upperLipPress", "upperLipPucker", "jawOpen",
    ],
    "LowerLip": [
        "mouthSmileLeft", "mouthSmileRight", "lowerLipRaise", "lowerLipDepress",
        "lowerLipOut", "lowerLipIn", "lowerLipPressLeft", "lowerLipPressRight", "jawOpen",
    ],
    "Teeth_Lower": ["jawOpen"],
    "Gum_Lower": ["jawOpen"],
    "Tongue_Morphs": [
        "jawOpen", "tongueOut", "tongueUp", "tongueDown",
        "tongueCurl", "tongueLeft", "tongueRight",
    ],
}
EXTRA_PROPERTIES = [
    "upperLipRaiseLeft", "upperLipRaiseRight", "upperLipSneerLeft", "upperLipSneerRight",
    "upperLipPress", "upperLipPucker",
    "lowerLipRaise", "lowerLipDepress", "lowerLipOut", "lowerLipIn",
    "lowerLipPressLeft", "lowerLipPressRight",
    "tongueOut", "tongueUp", "tongueDown", "tongueCurl", "tongueLeft", "tongueRight",
]
ALL_PROPERTIES = list(dict.fromkeys([*TARGET_BINDINGS.values(), *EXTRA_PROPERTIES]))


def _matching_brace(text: str, opening: int) -> int:
    """Return matching closing brace, ignoring braces in QML comments/strings."""
    depth = 0
    quote = None
    escaped = False
    line_comment = False
    block_comment = False
    index = opening
    while index < len(text):
        char = text[index]
        nxt = text[index + 1] if index + 1 < len(text) else ""
        if line_comment:
            if char == "\n":
                line_comment = False
        elif block_comment:
            if char == "*" and nxt == "/":
                block_comment = False
                index += 1
        elif quote is not None:
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif char == quote:
                quote = None
        elif char == "/" and nxt == "/":
            line_comment = True
            index += 1
        elif char == "/" and nxt == "*":
            block_comment = True
            index += 1
        elif char in ('"', "'"):
            quote = char
        elif char == "{":
            depth += 1
        elif char == "}":
            depth -= 1
            if depth == 0:
                return index + 1
        index += 1
    raise ValueError("Unclosed QML block")


def _blocks(text: str, type_name: str):
    cursor = 0
    token = re.compile(r"\b" + re.escape(type_name) + r"\s*\{")
    while match := token.search(text, cursor):
        opening = text.find("{", match.start(), match.end())
        end = _matching_brace(text, opening)
        yield match.start(), end, text[match.start():end]
        cursor = end


def _bind_weight(text: str, identifier: str, property_name: str) -> str:
    matches = [
        (start, end, block)
        for start, end, block in _blocks(text, "MorphTarget")
        if re.search(r"\bid\s*:\s*" + re.escape(identifier) + r"\b", block)
    ]
    if len(matches) != 1:
        raise ValueError(f"Expected exactly one MorphTarget declaration for {identifier}, found {len(matches)}")
    start, end, block = matches[0]
    weight = re.search(r"\bweight\s*:\s*([^\n}]+)", block)
    expected = f"node.{property_name}"
    if weight:
        if weight.group(1).strip() != expected:
            raise ValueError(f"{identifier} already has a conflicting weight binding")
        return text
    updated = block[:-1] + f"    weight: {expected}\n}}"
    return text[:start] + updated + text[end:]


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


def _bind_named_models(text: str) -> str:
    """Bind each oral model by objectName and ordered morphTargets list."""
    for object_name, properties in NAMED_MODEL_BINDINGS.items():
        marker = f'objectName: "{object_name}"'
        if marker not in text:
            continue
        model_blocks = [
            (start, end, block)
            for start, end, block in _blocks(text, "Model")
            if marker in block
        ]
        if len(model_blocks) != 1:
            raise ValueError(f"Expected exactly one Model block named {object_name!r}, found {len(model_blocks)}")
        _, _, block = model_blocks[0]
        listing = re.search(r"\bmorphTargets\s*:\s*\[([^]]*)\]", block, re.DOTALL)
        if not listing:
            raise ValueError(f"Model {object_name!r} has no morphTargets list")
        identifiers = re.findall(r"\bmorphTarget(?:\d+)?\b", listing.group(1))
        if len(identifiers) != len(properties):
            raise ValueError(
                f"Model {object_name!r} has {len(identifiers)} morph targets, expected {len(properties)}"
            )
        for identifier, property_name in zip(identifiers, properties):
            text = _bind_weight(text, identifier, property_name)
    return text


def bind_semantic_morphs(qml_text: str) -> str:
    root = re.compile(r"\bNode\s*\{\s*\n\s*id:\s*node\b")
    roots = list(root.finditer(qml_text))
    if len(roots) != 1:
        raise ValueError("Expected exactly one generated root Node with id 'node'")

    output = qml_text
    for target_id, property_name in TARGET_BINDINGS.items():
        output = _bind_weight(output, target_id, property_name)

    missing = []
    for name in ALL_PROPERTIES:
        declarations = re.findall(
            r"(?m)^\s*property\s+real\s+" + re.escape(name) + r"\s*:", output
        )
        if len(declarations) > 1:
            raise ValueError(f"Duplicate root property declaration: {name}")
        if not declarations:
            missing.append(name)

    roots = list(root.finditer(output))
    if len(roots) != 1:
        raise ValueError("Expected exactly one generated root Node")
    if missing:
        line_end = output.find("\n", roots[0].end())
        if line_end < 0:
            raise ValueError("Generated root Node header is incomplete")
        properties = "    // Semantic facial controls supplied by AvatarPresentationBridge.\n"
        properties += "".join(f"    property real {name}: 0.0\n" for name in missing)
        output = output[:line_end + 1] + properties + output[line_end + 1:]

    output = _bind_named_models(output)
    return _remove_baked_weight_animations(output)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    result = bind_semantic_morphs(args.input.read_text(encoding="utf-8"))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(result, encoding="utf-8")
    print(f"Bound {len(TARGET_BINDINGS)} facial channels and named oral models; removed conflicting baked weight keyframes.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
