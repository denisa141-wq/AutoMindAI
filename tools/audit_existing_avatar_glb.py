#!/usr/bin/env python3
"""Read-only structural audit of the existing AutoMindAI MHR-126 GLB artifact."""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import struct
from pathlib import Path
from typing import Any

GLB_MAGIC = 0x46546C67
JSON_CHUNK = 0x4E4F534A
BIN_CHUNK = 0x004E4942
COMPONENTS = {
    5120: ("b", 1), 5121: ("B", 1), 5122: ("h", 2),
    5123: ("H", 2), 5125: ("I", 4), 5126: ("f", 4),
}
TYPE_WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


class AuditError(ValueError):
    pass


def parse_glb(data: bytes) -> tuple[dict[str, Any], bytes]:
    if len(data) < 20:
        raise AuditError("GLB header or first chunk is truncated")
    magic, version, declared_length = struct.unpack_from("<III", data, 0)
    if magic != GLB_MAGIC or version != 2:
        raise AuditError("input must be a glTF 2.0 binary GLB")
    if declared_length != len(data):
        raise AuditError("GLB declared length does not match file length")
    offset = 12
    document = None
    binary = None
    while offset < len(data):
        if offset + 8 > len(data):
            raise AuditError("truncated GLB chunk header")
        length, chunk_type = struct.unpack_from("<II", data, offset)
        offset += 8
        end = offset + length
        if end > len(data):
            raise AuditError("GLB chunk extends beyond file")
        chunk = data[offset:end]
        if chunk_type == JSON_CHUNK:
            if document is not None:
                raise AuditError("GLB contains multiple JSON chunks")
            try:
                document = json.loads(chunk.decode("utf-8").rstrip(" \t\r\n\0"))
            except (UnicodeDecodeError, json.JSONDecodeError) as exc:
                raise AuditError(f"invalid GLB JSON chunk: {exc}") from exc
        elif chunk_type == BIN_CHUNK:
            if binary is not None:
                raise AuditError("GLB contains multiple BIN chunks")
            binary = chunk
        offset = end
    if not isinstance(document, dict) or binary is None:
        raise AuditError("GLB must contain one JSON and one BIN chunk")
    return document, binary


def accessor_values(document: dict[str, Any], binary: bytes, accessor_index: int) -> list[tuple[Any, ...]]:
    """Decode a glTF accessor, including its optional sparse overlay.

    glTF 2.0 permits an accessor without bufferView: its base values are zero.
    Sparse accessors then replace the indexed rows. This is used by Blender's
    exporter for compact facial morph-target deltas.
    """
    accessors = document.get("accessors", [])
    views = document.get("bufferViews", [])
    if type(accessor_index) is not int or accessor_index < 0 or accessor_index >= len(accessors):
        raise AuditError(f"invalid accessor index: {accessor_index}")
    accessor = accessors[accessor_index]
    if not isinstance(accessor, dict):
        raise AuditError(f"accessor {accessor_index} must be an object")

    component = COMPONENTS.get(accessor.get("componentType"))
    width = TYPE_WIDTH.get(accessor.get("type"))
    count = accessor.get("count")
    if component is None or width is None or type(count) is not int or count < 0:
        raise AuditError(f"accessor {accessor_index} has unsupported component/type/count")
    fmt, component_size = component
    element_size = width * component_size

    def decode_view(
        view_index: Any, row_width: int, row_count: int, byte_offset: Any,
        row_component_size: int, row_format: str, label: str,
    ) -> list[tuple[Any, ...]]:
        if type(view_index) is not int or view_index < 0 or view_index >= len(views):
            raise AuditError(f"accessor {accessor_index} {label} has no valid bufferView")
        view = views[view_index]
        if not isinstance(view, dict) or view.get("buffer", 0) != 0:
            raise AuditError(f"accessor {accessor_index} {label} references an unsupported buffer")
        view_offset = view.get("byteOffset", 0)
        view_length = view.get("byteLength")
        if type(view_offset) is not int or view_offset < 0 or type(view_length) is not int or view_length < 0:
            raise AuditError(f"accessor {accessor_index} {label} has invalid bufferView bounds")
        if type(byte_offset) is not int or byte_offset < 0:
            raise AuditError(f"accessor {accessor_index} {label} has invalid byteOffset")
        row_size = row_width * row_component_size
        stride = view.get("byteStride", row_size)
        if type(stride) is not int or stride < row_size or stride % row_component_size:
            raise AuditError(f"accessor {accessor_index} {label} has invalid byteStride")
        required = 0 if row_count == 0 else (row_count - 1) * stride + row_size
        if byte_offset + required > view_length:
            raise AuditError(f"accessor {accessor_index} {label} exceeds its bufferView")
        start = view_offset + byte_offset
        if start + required > len(binary):
            raise AuditError(f"accessor {accessor_index} {label} exceeds GLB binary chunk")
        return [
            struct.unpack_from("<" + row_format * row_width, binary, start + row * stride)
            for row in range(row_count)
        ]

    if "bufferView" in accessor:
        values = decode_view(
            accessor.get("bufferView"), width, count, accessor.get("byteOffset", 0),
            component_size, fmt, "base data",
        )
    else:
        if accessor.get("byteOffset", 0) != 0:
            raise AuditError(f"accessor {accessor_index} has byteOffset without bufferView")
        values = [(0,) * width for _ in range(count)]

    sparse = accessor.get("sparse")
    if sparse is not None:
        if not isinstance(sparse, dict):
            raise AuditError(f"accessor {accessor_index} has invalid sparse descriptor")
        sparse_count = sparse.get("count")
        indices = sparse.get("indices")
        sparse_values = sparse.get("values")
        if type(sparse_count) is not int or sparse_count < 0 or sparse_count > count:
            raise AuditError(f"accessor {accessor_index} has invalid sparse count")
        if not isinstance(indices, dict) or not isinstance(sparse_values, dict):
            raise AuditError(f"accessor {accessor_index} has incomplete sparse descriptors")

        index_component = COMPONENTS.get(indices.get("componentType"))
        if index_component is None or index_component[0] not in ("B", "H", "I"):
            raise AuditError(f"accessor {accessor_index} has invalid sparse index componentType")
        index_format, index_size = index_component
        sparse_indices = decode_view(
            indices.get("bufferView"), 1, sparse_count, indices.get("byteOffset", 0),
            index_size, index_format, "sparse indices",
        )
        sparse_rows = decode_view(
            sparse_values.get("bufferView"), width, sparse_count, sparse_values.get("byteOffset", 0),
            component_size, fmt, "sparse values",
        )

        previous_index = -1
        for index_row, value_row in zip(sparse_indices, sparse_rows):
            target_index = index_row[0]
            if target_index <= previous_index or target_index >= count:
                raise AuditError(f"accessor {accessor_index} has unordered or out-of-range sparse indices")
            previous_index = target_index
            values[target_index] = value_row

    if accessor.get("normalized") is True:
        if fmt == "B":
            values = [tuple(value / 255.0 for value in row) for row in values]
        elif fmt == "H":
            values = [tuple(value / 65535.0 for value in row) for row in values]
        elif fmt == "b":
            values = [tuple(max(value / 127.0, -1.0) for value in row) for row in values]
        elif fmt == "h":
            values = [tuple(max(value / 32767.0, -1.0) for value in row) for row in values]
    return values

def audit_glb_bytes(
    data: bytes, rig_manifest: Any, expression_map: Any,
    expression_catalog: Any, identity_profile: Any,
) -> dict[str, Any]:
    errors: list[str] = []
    warnings: list[str] = []
    document, binary = parse_glb(data)
    if not isinstance(rig_manifest, dict):
        raise AuditError("rig manifest must be a JSON object")
    if not isinstance(expression_map, dict) or not isinstance(expression_catalog, dict):
        raise AuditError("expression map and catalog must be JSON objects")
    if not isinstance(identity_profile, dict):
        raise AuditError("identity profile must be a JSON object")

    asset = document.get("asset", {})
    if not isinstance(asset, dict) or asset.get("version") != "2.0":
        errors.append("asset.version must be glTF 2.0")

    nodes = document.get("nodes", [])
    skins = document.get("skins", [])
    meshes = document.get("meshes", [])
    if not isinstance(nodes, list) or not isinstance(skins, list) or not isinstance(meshes, list):
        raise AuditError("nodes, skins and meshes must be arrays")
    if len(skins) != 1:
        errors.append(f"expected exactly one skin, got {len(skins)}")
    if len(meshes) < 1:
        errors.append("GLB must contain at least one mesh")
    mesh_nodes = [
        node for node in nodes
        if isinstance(node, dict) and isinstance(node.get("mesh"), int)
    ]
    if not mesh_nodes or any(node.get("skin") != 0 for node in mesh_nodes):
        errors.append("every mesh node must be bound to the canonical GLB skin")

    skin = skins[0] if len(skins) == 1 else {}
    joint_nodes = skin.get("joints", []) if isinstance(skin, dict) else []
    if not isinstance(joint_nodes, list):
        joint_nodes = []
        errors.append("skin.joints must be an array")
    joint_nodes_valid = all(type(index) is int for index in joint_nodes)
    if (
        not joint_nodes_valid
        or len(joint_nodes) != 126
        or len(set(joint_nodes)) != 126
    ):
        errors.append("GLB skin must reference 126 unique joint nodes")
    valid_joint_nodes = [
        index for index in joint_nodes
        if type(index) is int and 0 <= index < len(nodes)
    ]
    joint_names = []
    for node_index in joint_nodes:
        if type(node_index) is not int or node_index < 0 or node_index >= len(nodes):
            errors.append(f"skin references invalid node index: {node_index}")
            continue
        name = nodes[node_index].get("name") if isinstance(nodes[node_index], dict) else None
        if not isinstance(name, str) or not name:
            errors.append(f"skin joint node {node_index} has no name")
            continue
        joint_names.append(name)

    expected_joints = rig_manifest.get("required_joints")
    expected_joints_valid = (
        isinstance(expected_joints, list)
        and all(isinstance(name, str) and name for name in expected_joints)
    )
    if (
        not expected_joints_valid
        or len(expected_joints) != 126
        or len(set(expected_joints)) != 126
    ):
        errors.append("rig manifest must contain 126 unique required joints")
        expected_joints = []
    if len(joint_names) != len(joint_nodes) or len(set(joint_names)) != len(joint_names):
        errors.append("GLB skin joint names must be present and unique")
    missing = sorted(set(expected_joints) - set(joint_names))
    unexpected = sorted(set(joint_names) - set(expected_joints))
    if missing:
        errors.append(f"GLB is missing required MHR joints: {missing[:12]}")
    if unexpected:
        errors.append(f"GLB contains unexpected skin joints: {unexpected[:12]}")

    parents: dict[int, int] = {}
    for parent_index, node in enumerate(nodes):
        if not isinstance(node, dict):
            continue
        for child in node.get("children", []):
            if type(child) is int and 0 <= child < len(nodes):
                if child in parents:
                    errors.append(f"GLB node {child} has multiple parents")
                parents[child] = parent_index
    joint_set = set(valid_joint_nodes)
    roots = [index for index in valid_joint_nodes if index not in parents or parents[index] not in joint_set]
    if len(roots) != 1:
        errors.append(f"GLB skin joint hierarchy must have exactly one root, got {len(roots)}")
    # Detect cycles in the parent chain of every joint.
    for start in valid_joint_nodes:
        seen: set[int] = set()
        current = start
        while current in parents and parents[current] in joint_set:
            if current in seen:
                errors.append(f"cycle detected in GLB joint hierarchy at node {start}")
                break
            seen.add(current)
            current = parents[current]

    inverse_bind_accessor = skin.get("inverseBindMatrices") if isinstance(skin, dict) else None
    inverse_bind_count = None
    if inverse_bind_accessor is None:
        errors.append("canonical MHR skin must include inverseBindMatrices")
    else:
        try:
            accessor = document.get("accessors", [])[inverse_bind_accessor]
            if accessor.get("type") != "MAT4":
                errors.append("inverseBindMatrices accessor must use MAT4")
            inverse_bind_count = len(accessor_values(document, binary, inverse_bind_accessor))
            if inverse_bind_count != len(joint_nodes):
                errors.append("inverseBindMatrices count must equal skin joint count")
        except (AuditError, IndexError, TypeError) as exc:
            errors.append(f"invalid inverseBindMatrices accessor: {exc}")

    vertex_count = 0
    weighted_vertices = 0
    zero_weight_vertices = 0
    non_normalized_vertices = 0
    invalid_weight_values = 0
    invalid_joint_indices = 0
    duplicate_joint_influences = 0
    max_influences = 0
    morph_target_count = 0
    semantic_shape_count = 0
    mesh_names = []
    primitive_count = 0

    catalog_rows = expression_catalog.get("channels", [])
    if not isinstance(catalog_rows, list):
        errors.append("MHR expression catalog channels must be an array")
        catalog_rows = []
    shape_by_coefficient = {
        row.get("coefficient_index"): row.get("shape_key")
        for row in catalog_rows
        if isinstance(row, dict)
        and type(row.get("coefficient_index")) is int
        and isinstance(row.get("shape_key"), str)
    }
    mapped_indices: set[int] = set()
    channels = expression_map.get("channels", {})
    if not isinstance(channels, dict):
        errors.append("expression map channels must be an object")
        channels = {}
    for name, channel in channels.items():
        if not isinstance(channel, dict):
            errors.append(f"expression channel {name} must be an object")
            continue
        indices = channel.get("indices", [])
        if not isinstance(indices, list):
            errors.append(f"expression channel {name} indices must be an array")
            continue
        for index in indices:
            if type(index) is not int or index not in shape_by_coefficient:
                errors.append(f"expression coefficient index {index} is absent from canonical catalog")
            else:
                mapped_indices.add(index)

    for mesh in meshes:
        if not isinstance(mesh, dict):
            errors.append("mesh entry must be an object")
            continue
        mesh_names.append(mesh.get("name", ""))
        targets = mesh.get("extras", {}).get("targetNames", []) if isinstance(mesh.get("extras"), dict) else []
        if not isinstance(targets, list) or not all(isinstance(name, str) and name for name in targets):
            errors.append("mesh.extras.targetNames must be a list of non-empty strings")
            targets = []
        primitives = mesh.get("primitives", [])
        if not isinstance(primitives, list):
            errors.append("mesh primitives must be an array")
            continue
        for primitive in primitives:
            primitive_count += 1
            attributes = primitive.get("attributes", {}) if isinstance(primitive, dict) else {}
            if not isinstance(attributes, dict) or "POSITION" not in attributes:
                errors.append("mesh primitive has no POSITION attribute")
                continue
            try:
                positions = accessor_values(document, binary, attributes["POSITION"])
                count = len(positions)
                vertex_count += count
                joint_sets = sorted(
                    (key for key in attributes if key.startswith("JOINTS_")),
                    key=lambda key: int(key.split("_")[1]),
                )
                weight_sets = sorted(
                    (key for key in attributes if key.startswith("WEIGHTS_")),
                    key=lambda key: int(key.split("_")[1]),
                )
                if not joint_sets or len(joint_sets) != len(weight_sets):
                    errors.append("each JOINTS_n attribute must have a matching WEIGHTS_n attribute")
                    continue
                decoded_joints = [accessor_values(document, binary, attributes[key]) for key in joint_sets]
                decoded_weights = [accessor_values(document, binary, attributes[key]) for key in weight_sets]
                if any(len(rows) != count for rows in decoded_joints + decoded_weights):
                    errors.append("POSITION, JOINTS and WEIGHTS accessor counts must match")
                    continue
                for vertex in range(count):
                    influences: list[tuple[int, float]] = []
                    for joint_rows, weight_rows in zip(decoded_joints, decoded_weights):
                        for joint, weight in zip(joint_rows[vertex], weight_rows[vertex]):
                            joint_index, value = int(joint), float(weight)
                            if not math.isfinite(value) or value < 0.0 or value > 1.00001:
                                invalid_weight_values += 1
                            if value > 0.0:
                                influences.append((joint_index, value))
                                if joint_index < 0 or joint_index >= len(joint_nodes):
                                    invalid_joint_indices += 1
                    if not influences:
                        zero_weight_vertices += 1
                        continue
                    weighted_vertices += 1
                    if len({joint for joint, _ in influences}) != len(influences):
                        duplicate_joint_influences += 1
                    max_influences = max(max_influences, len(influences))
                    total = sum(value for _, value in influences)
                    if abs(total - 1.0) > 1.0e-3:
                        non_normalized_vertices += 1
            except (AuditError, KeyError, TypeError, ValueError, IndexError) as exc:
                errors.append(f"mesh accessor audit failed: {exc}")
                continue

            primitive_targets = primitive.get("targets", [])
            if not isinstance(primitive_targets, list):
                errors.append("primitive targets must be an array")
                primitive_targets = []
            morph_target_count += len(primitive_targets)
            if len(targets) != len(primitive_targets):
                errors.append("mesh.extras.targetNames count must match primitive morph target count")
            target_names = set(targets) if isinstance(targets, list) else set()
            for index in mapped_indices:
                expected_name = shape_by_coefficient[index]
                if expected_name not in target_names:
                    errors.append(f"semantic expression target missing from GLB: {expected_name}")
                else:
                    semantic_shape_count += 1
            for target in primitive_targets:
                if not isinstance(target, dict) or "POSITION" not in target:
                    errors.append("each facial morph target must contain POSITION deltas")
                    continue
                try:
                    deltas = accessor_values(document, binary, target["POSITION"])
                    if len(deltas) != count:
                        errors.append("morph POSITION accessor count must match base mesh vertex count")
                except (AuditError, KeyError, TypeError, ValueError) as exc:
                    errors.append(f"morph accessor audit failed: {exc}")

    if vertex_count < 1:
        errors.append("GLB must contain vertices")
    if weighted_vertices != vertex_count:
        errors.append("every exported vertex must have at least one positive skin influence")
    if zero_weight_vertices:
        errors.append(f"{zero_weight_vertices} vertices have zero skin weight")
    if invalid_weight_values:
        errors.append(f"{invalid_weight_values} invalid skin weight values")
    if invalid_joint_indices:
        errors.append(f"{invalid_joint_indices} joint indices exceed skin.joints")
    if non_normalized_vertices:
        errors.append(f"{non_normalized_vertices} vertices have non-normalized skin weights")
    if duplicate_joint_influences:
        warnings.append(f"{duplicate_joint_influences} vertices contain duplicate joint influences")
    if max_influences > 8:
        errors.append(f"max influences per vertex exceeds glTF limit 8: {max_influences}")

    if morph_target_count < 1:
        errors.append("GLB must contain facial morph targets")
    if not mapped_indices:
        warnings.append("no semantic facial coefficients mapped; facial control coverage NOT MEASURED")

    profile_id = identity_profile.get("profile_id")
    if profile_id != "automindai_female_primary_v1" or identity_profile.get("identity_lock") is not True:
        errors.append("canonical avatar identity profile must remain automindai_female_primary_v1 and locked")
    if len(document.get("materials", [])) == 0:
        warnings.append("GLB contains no materials; photorealistic skin, hair and clothing appearance is NOT MEASURED")
    if not any("hair" in str(name).lower() for name in mesh_names):
        warnings.append("no hair mesh in this MHR body GLB; hair asset presence and appearance are NOT MEASURED")
    if not any("cloth" in str(name).lower() or "jacket" in str(name).lower() for name in mesh_names):
        warnings.append("no clothing mesh in this MHR body GLB; clothing asset presence and appearance are NOT MEASURED")

    return {
        "schema_version": 1,
        "status": "FAIL" if errors else ("PASS_WITH_WARNINGS" if warnings else "PASS"),
        "asset_kind": "existing AutoMindAI MHR-126 body-rig source artifact",
        "identity_profile_id": profile_id,
        "glb_sha256": hashlib.sha256(data).hexdigest(),
        "glb_bytes": len(data),
        "node_count": len(nodes),
        "skin_count": len(skins),
        "joint_count": len(joint_nodes),
        "joint_names_unique": len(set(joint_names)) == len(joint_names),
        "joint_hierarchy_root_count": len(roots),
        "inverse_bind_matrix_count": inverse_bind_count,
        "mesh_names": mesh_names,
        "primitive_count": primitive_count,
        "vertex_count": vertex_count,
        "weighted_vertex_count": weighted_vertices,
        "zero_weight_vertex_count": zero_weight_vertices,
        "non_normalized_vertex_count": non_normalized_vertices,
        "invalid_weight_value_count": invalid_weight_values,
        "invalid_joint_index_count": invalid_joint_indices,
        "duplicate_joint_influence_vertex_count": duplicate_joint_influences,
        "max_influences_per_vertex": max_influences,
        "morph_target_count": morph_target_count,
        "semantic_expression_index_count": len(mapped_indices),
        "semantic_expression_shape_count": semantic_shape_count,
        "materials_count": len(document.get("materials", [])),
        "errors": errors,
        "warnings": warnings,
        "source_asset_modified": False,
        "audit_mode": "read_only",
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--glb", type=Path, required=True)
    parser.add_argument("--rig-manifest", type=Path, required=True)
    parser.add_argument("--expression-map", type=Path, required=True)
    parser.add_argument("--expression-catalog", type=Path, required=True)
    parser.add_argument("--identity-profile", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    try:
        paths = (args.glb, args.rig_manifest, args.expression_map, args.expression_catalog, args.identity_profile)
        if any(not path.is_file() for path in paths):
            raise AuditError("one or more input files do not exist")
        report = audit_glb_bytes(
            args.glb.read_bytes(),
            json.loads(args.rig_manifest.read_text(encoding="utf-8")),
            json.loads(args.expression_map.read_text(encoding="utf-8")),
            json.loads(args.expression_catalog.read_text(encoding="utf-8")),
            json.loads(args.identity_profile.read_text(encoding="utf-8")),
        )
    except (OSError, json.JSONDecodeError, AuditError) as exc:
        print(f"FAIL: {exc}")
        return 2
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(json.dumps(report, ensure_ascii=False))
    return 2 if report["status"] == "FAIL" else 0


if __name__ == "__main__":
    raise SystemExit(main())
