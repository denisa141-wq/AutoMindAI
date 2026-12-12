#!/usr/bin/env python3
"""Validate a GLB/glTF avatar against AutoMindAI's named facial and hair rig contract.

This checks the glTF structure and rig names. It does not render the model or
prove that the weights produce visually correct deformations.
"""
from __future__ import annotations

import argparse
import json
import struct
import sys
from pathlib import Path
from typing import Any

GLB_MAGIC = 0x46546C67
JSON_CHUNK = 0x4E4F534A
MAX_ASSET_BYTES = 512 * 1024 * 1024


class ValidationError(ValueError):
    pass


def load_gltf_document(path: Path) -> dict[str, Any]:
    try:
        size = path.stat().st_size
    except OSError as exc:
        raise ValidationError(f"Cannot access asset: {exc}") from exc
    if size <= 0 or size > MAX_ASSET_BYTES:
        raise ValidationError(f"Asset size must be between 1 byte and {MAX_ASSET_BYTES} bytes")

    try:
        data = path.read_bytes()
    except OSError as exc:
        raise ValidationError(f"Cannot read asset: {exc}") from exc

    if path.suffix.lower() == ".glb":
        if len(data) < 20:
            raise ValidationError("GLB header or JSON chunk is truncated")
        magic, version, declared_length = struct.unpack_from("<III", data, 0)
        if magic != GLB_MAGIC:
            raise ValidationError("Invalid GLB magic header")
        if version != 2:
            raise ValidationError(f"Unsupported GLB version: {version}; expected 2")
        if declared_length != len(data):
            raise ValidationError("GLB declared length does not match file length")

        offset = 12
        document = None
        while offset + 8 <= len(data):
            chunk_length, chunk_type = struct.unpack_from("<II", data, offset)
            offset += 8
            end = offset + chunk_length
            if end > len(data):
                raise ValidationError("GLB chunk extends beyond file length")
            if chunk_type == JSON_CHUNK:
                if document is not None:
                    raise ValidationError("GLB contains multiple JSON chunks")
                try:
                    document = json.loads(data[offset:end].decode("utf-8").rstrip(" \t\r\n\0"))
                except (UnicodeDecodeError, json.JSONDecodeError) as exc:
                    raise ValidationError(f"Invalid GLB JSON chunk: {exc}") from exc
            offset = end
        if offset != len(data):
            raise ValidationError("GLB has an incomplete chunk header")
        if document is None:
            raise ValidationError("GLB has no JSON chunk")
    elif path.suffix.lower() == ".gltf":
        try:
            document = json.loads(data.decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError) as exc:
            raise ValidationError(f"Invalid glTF JSON: {exc}") from exc
    else:
        raise ValidationError("Asset extension must be .glb or .gltf")

    if not isinstance(document, dict):
        raise ValidationError("glTF root must be a JSON object")
    asset = document.get("asset")
    if not isinstance(asset, dict) or asset.get("version") != "2.0":
        raise ValidationError("Asset must declare glTF version 2.0")
    return document


def validate_document(document: dict[str, Any], manifest: dict[str, Any]) -> list[str]:
    errors: list[str] = []
    nodes = document.get("nodes", [])
    meshes = document.get("meshes", [])
    skins = document.get("skins", [])
    if not isinstance(nodes, list) or not isinstance(meshes, list) or not isinstance(skins, list):
        return ["nodes, meshes and skins must be arrays"]

    node_names = {
        node.get("name")
        for node in nodes
        if isinstance(node, dict) and isinstance(node.get("name"), str)
    }
    skin_joint_names: set[str] = set()
    for skin in skins:
        if not isinstance(skin, dict):
            continue
        joint_indices = skin.get("joints", [])
        if not isinstance(joint_indices, list):
            errors.append("skin.joints must be an array")
            continue
        for index in joint_indices:
            if not isinstance(index, int) or isinstance(index, bool) or not 0 <= index < len(nodes):
                errors.append(f"skin contains invalid joint node index: {index!r}")
                continue
            node = nodes[index]
            if isinstance(node, dict) and isinstance(node.get("name"), str):
                skin_joint_names.add(node["name"])

    required_joints = manifest.get("required_joints", [])
    if not isinstance(required_joints, list) or not all(isinstance(x, str) for x in required_joints):
        errors.append("manifest.required_joints must be an array of strings")
    else:
        for name in required_joints:
            if name not in node_names:
                errors.append(f"Missing required joint node: {name}")
            elif name not in skin_joint_names:
                errors.append(f"Required joint is not referenced by any skin: {name}")

    required_nodes = manifest.get("required_nodes", [])
    if not isinstance(required_nodes, list) or not all(isinstance(x, str) for x in required_nodes):
        errors.append("manifest.required_nodes must be an array of strings")
    else:
        for name in required_nodes:
            if name not in node_names:
                errors.append(f"Missing required node: {name}")

    available_targets: set[str] = set()
    for mesh_index, mesh in enumerate(meshes):
        if not isinstance(mesh, dict):
            errors.append(f"mesh[{mesh_index}] must be an object")
            continue
        extras = mesh.get("extras", {})
        target_names = extras.get("targetNames") if isinstance(extras, dict) else None
        if target_names is None:
            continue
        if not isinstance(target_names, list) or not all(isinstance(x, str) for x in target_names):
            errors.append(f"mesh[{mesh_index}].extras.targetNames must be an array of strings")
            continue
        available_targets.update(target_names)
        primitives = mesh.get("primitives", [])
        if not isinstance(primitives, list) or not primitives:
            errors.append(f"mesh[{mesh_index}] has target names but no primitives")
            continue
        for primitive_index, primitive in enumerate(primitives):
            if not isinstance(primitive, dict):
                errors.append(f"mesh[{mesh_index}] primitive[{primitive_index}] must be an object")
                continue
            targets = primitive.get("targets", [])
            if not isinstance(targets, list) or len(targets) != len(target_names):
                count = len(targets) if isinstance(targets, list) else "invalid"
                errors.append(
                    f"mesh[{mesh_index}] primitive[{primitive_index}] has "
                    f"{count} morph targets but {len(target_names)} target names"
                )

    required_targets = manifest.get("required_morph_targets", [])
    if not isinstance(required_targets, list) or not all(isinstance(x, str) for x in required_targets):
        errors.append("manifest.required_morph_targets must be an array of strings")
    else:
        for name in required_targets:
            if name not in available_targets:
                errors.append(f"Missing required morph target: {name}")

    animations = document.get("animations", [])
    if not isinstance(animations, list) or not animations:
        errors.append("GLB must contain at least one facial animation clip")
    else:
        has_morph_weights = any(
            isinstance(channel, dict)
            and isinstance(channel.get("target"), dict)
            and channel["target"].get("path") == "weights"
            for animation in animations
            if isinstance(animation, dict)
            for channel in animation.get("channels", [])
            if isinstance(animation.get("channels", []), list)
        )
        if not has_morph_weights:
            errors.append("GLB animations must include at least one morph-weight channel")

    return errors


SUPPORTED_MANIFEST_SCHEMA_VERSIONS = frozenset({1, 2, 3})


def validate_manifest_schema(manifest: Any) -> None:
    """Reject unknown manifest formats while accepting current and legacy contracts."""
    if not isinstance(manifest, dict):
        raise ValidationError("Rig manifest root must be a JSON object")
    version = manifest.get("schema_version")
    if not isinstance(version, int) or isinstance(version, bool) or version not in SUPPORTED_MANIFEST_SCHEMA_VERSIONS:
        supported = ", ".join(str(value) for value in sorted(SUPPORTED_MANIFEST_SCHEMA_VERSIONS))
        raise ValidationError(f"Unsupported or invalid rig manifest schema: {version!r}; supported versions: {supported}")



def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("asset", type=Path, help="Avatar .glb or .gltf file")
    parser.add_argument(
        "--manifest",
        type=Path,
        default=Path(__file__).resolve().parents[1] / "assets" / "avatar_rig_manifest.json",
        help="Rig contract JSON (defaults to the repository manifest)",
    )
    args = parser.parse_args(argv)

    try:
        manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
        validate_manifest_schema(manifest)
        document = load_gltf_document(args.asset)
        errors = validate_document(document, manifest)
    except (OSError, json.JSONDecodeError, ValidationError) as exc:
        print(f"Avatar rig validation failed: {exc}", file=sys.stderr)
        return 2

    if errors:
        print("Avatar rig validation failed:")
        for error in errors:
            print(f" - {error}")
        return 1

    print("Avatar rig contract passed.")
    print("Required facial morph targets and skin joints are present.")
    print("Note: visual deformation and animation quality still require a render test.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
