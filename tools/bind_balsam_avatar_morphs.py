#!/usr/bin/env python3
"""Bind semantic facial channels to Balsam-generated QML models.

New assets are resolved by stable model identity and ordered morph-target
lists. Numeric morphTarget IDs remain only as a compatibility fallback for
legacy Balsam output. The transformation is idempotent.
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

EYE_LEFT = [
    "eyeBlinkLeft", "eyeLookUpLeft", "eyeLookDownLeft",
    "eyeLookInLeft", "eyeLookOutLeft",
]
EYE_RIGHT = [
    "eyeBlinkRight", "eyeLookUpRight", "eyeLookDownRight",
    "eyeLookInRight", "eyeLookOutRight",
]

NAMED_MODEL_BINDINGS = {
    "Face_Morphs": [
        "eyeBlinkLeft", "eyeBlinkRight", "browDownLeft",
        "browDownRight", "browInnerUpLeft", "browInnerUpRight",
    ],
    "FaceLower_Morphs": [
        "mouthSmileLeft", "mouthSmileRight", "mouthFrownLeft",
        "mouthFrownRight", "jawOpen", "mouthPucker",
    ],
    "EyeWhite.L": EYE_LEFT,
    "BlueIris.L": EYE_LEFT,
    "Pupil.L": EYE_LEFT + ["pupilDilate"],
    "Gloss_Cornea.L": EYE_LEFT,
    "Gloss_Lashes.L": EYE_LEFT,
    "UpperEyelid.L": [
        "upperEyelidRaiseLeft", "upperEyelidLowerLeft",
        "upperEyelidTightenLeft", "upperEyelidRelaxLeft",
    ],
    "LowerEyelid.L": [
        "lowerEyelidRaiseLeft", "lowerEyelidLowerLeft",
        "lowerEyelidTightenLeft", "lowerEyelidRelaxLeft",
    ],
    "EyeWhite.R": EYE_RIGHT,
    "BlueIris.R": EYE_RIGHT,
    "Pupil.R": EYE_RIGHT + ["pupilDilate"],
    "Gloss_Cornea.R": EYE_RIGHT,
    "Gloss_Lashes.R": EYE_RIGHT,
    "UpperEyelid.R": [
        "upperEyelidRaiseRight", "upperEyelidLowerRight",
        "upperEyelidTightenRight", "upperEyelidRelaxRight",
    ],
    "LowerEyelid.R": [
        "lowerEyelidRaiseRight", "lowerEyelidLowerRight",
        "lowerEyelidTightenRight", "lowerEyelidRelaxRight",
    ],
    "NoseBridge_Morphs": [
        "noseBridgeCompress", "noseBridgeStretch", "noseBridgeNarrow",
    ],
    "NoseTip_Morphs": [
        "noseWrinkleLeft", "noseWrinkleRight", "noseSneerLeft", "noseSneerRight",
        "noseTipRaise", "noseTipLower", "nostrilFlareLeft", "nostrilFlareRight",
    ],
    "Philtrum_Morphs": [
        "philtrumRaise", "philtrumCompress", "subnasalSneerLeft", "subnasalSneerRight",
    ],
    "Cheek_Morphs.L": [
        "cheekRaiseLeft", "cheekSquintLeft", "cheekPuffLeft", "cheekSuckLeft",
    ],
    "Cheek_Morphs.R": [
        "cheekRaiseRight", "cheekSquintRight", "cheekPuffRight", "cheekSuckRight",
    ],
    "MouthInterior": ["jawOpen"],
    "Jaw_Morphs": [
        "jawOpen", "jawForward", "jawLeft", "jawRight",
        "jawClench", "jawShiftLeft", "jawShiftRight",
    ],
    "UpperLip": [
        "mouthSmileLeft", "mouthSmileRight", "upperLipRaiseLeft", "upperLipRaiseRight",
        "upperLipSneerLeft", "upperLipSneerRight", "upperLipPress", "upperLipPucker",
    ],
    "LowerLip": [
        "mouthSmileLeft", "mouthSmileRight", "lowerLipRaise", "lowerLipDepress",
        "lowerLipOut", "lowerLipIn", "lowerLipPressLeft", "lowerLipPressRight",
    ],
    "Teeth_Lower": ["jawOpen", "tongueOut"],
    "Gum_Lower": ["jawOpen"],
    "Tongue_Morphs": [
        "jawOpen", "tongueOut", "tongueUp", "tongueDown",
        "tongueCurl", "tongueLeft", "tongueRight",
    ],
}

NODE_PROPERTIES = ["gazeYaw", "gazePitch"]
MORPH_PROPERTIES = list(dict.fromkeys([
    *TARGET_BINDINGS.values(),
    *(name for properties in NAMED_MODEL_BINDINGS.values() for name in properties),
]))
ALL_PROPERTIES = [*MORPH_PROPERTIES, *NODE_PROPERTIES]
FACE_MODELS = {"Face_Morphs", "FaceLower_Morphs"}
EYE_GAZE_MARKER = "// AutoMindAI semantic eye-gaze bindings"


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


def _model_identity(block: str) -> str:
    values = re.findall(r'\bobjectName\s*:\s*["\']([^"\']+)["\']', block)
    values += re.findall(r'\bsource\s*:\s*["\']([^"\']+)["\']', block)
    return re.sub(r"[^a-z0-9]", "", " ".join(values).lower())


def _bind_named_models(text: str):
    bound_ids = set()
    found_models = set()
    for model_name, properties in NAMED_MODEL_BINDINGS.items():
        needle = re.sub(r"[^a-z0-9]", "", model_name.lower())
        matches = [
            (start, end, block)
            for start, end, block in _blocks(text, "Model")
            if needle in _model_identity(block)
        ]
        if not matches:
            continue
        if len(matches) != 1:
            raise ValueError(f"Expected exactly one Model matching {model_name!r}, found {len(matches)}")
        block = matches[0][2]
        listing = re.search(r"\bmorphTargets\s*:\s*\[([^]]*)\]", block, re.DOTALL)
        if not listing:
            raise ValueError(f"Model {model_name!r} has no morphTargets list")
        identifiers = re.findall(r"\bmorphTarget(?:\d+)?\b", listing.group(1))
        if len(identifiers) != len(properties):
            raise ValueError(
                f"Model {model_name!r} has {len(identifiers)} morph targets, expected {len(properties)}"
            )
        for identifier, property_name in zip(identifiers, properties):
            text = _bind_weight(text, identifier, property_name)
            bound_ids.add(identifier)
        found_models.add(model_name)

    face_found = found_models & FACE_MODELS
    if face_found and face_found != FACE_MODELS:
        missing = sorted(FACE_MODELS - face_found)
        raise ValueError(f"Incomplete named face rig; missing models: {', '.join(missing)}")
    return text, bound_ids, face_found == FACE_MODELS


def _bind_eye_joint_controls(text: str) -> str:
    if EYE_GAZE_MARKER in text:
        return text
    found = {
        eye: bool(re.search(r"\bid\s*:\s*" + re.escape(eye) + r"\b", text))
        for eye in ("eye_L", "eye_R")
    }
    if not any(found.values()):
        return text  # Legacy QML without named eye joints.
    if not all(found.values()):
        raise ValueError("Balsam QML contains only one of the required eye joints")

    marker = re.search(r"(?m)^\s*property\s+real\s+gazePitch\s*:\s*0(?:\.0+)?\s*$", text)
    if not marker:
        raise ValueError("Missing gazePitch root property for eye-joint binding")
    insert_at = marker.end()
    bindings = (
        f"\n    {EYE_GAZE_MARKER}\n"
        '    Binding { target: eye_L; property: "eulerRotation"; value: Qt.vector3d(-node.gazePitch * 12.0, 0.0, 90.0 + node.gazeYaw * 15.0) }\n'
        '    Binding { target: eye_R; property: "eulerRotation"; value: Qt.vector3d(-node.gazePitch * 12.0, 0.0, 90.0 + node.gazeYaw * 15.0) }\n'
    )
    return text[:insert_at] + bindings + text[insert_at:]


def _remove_baked_weight_animations(qml_text: str, bound_ids: set[str]) -> str:
    ranges = []
    for start, end, block in _blocks(qml_text, "KeyframeGroup"):
        target = re.search(r"\btarget\s*:\s*(morphTarget(?:\d+)?)\b", block)
        if target and target.group(1) in bound_ids and re.search(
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

    output, bound_ids, named_face_rig = _bind_named_models(qml_text)
    if not named_face_rig:
        # Legacy Balsam output did not expose stable model identities. Only
        # activate the numeric fallback when legacy target declarations are
        # actually present; named-only meshes (for example Teeth_Lower) must
        # not be forced to contain the unrelated legacy face rig.
        legacy_targets_present = any(
            re.search(
                r"\\bid\\s*:\\s*" + re.escape(target_id) + r"\\b",
                output,
            )
            for target_id in TARGET_BINDINGS
        )
        if legacy_targets_present:
            for target_id, property_name in TARGET_BINDINGS.items():
                output = _bind_weight(output, target_id, property_name)
                bound_ids.add(target_id)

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

    output = _bind_eye_joint_controls(output)
    return _remove_baked_weight_animations(output, bound_ids)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    result = bind_semantic_morphs(args.input.read_text(encoding="utf-8"))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(result, encoding="utf-8")
    print(
        f"Bound {len(MORPH_PROPERTIES)} semantic morph channels and "
        f"{len(NODE_PROPERTIES)} eye-joint controls; removed conflicting baked weight keyframes."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
