#!/usr/bin/env python3
"""Read-only inventory of POSITION morph targets in a binary glTF/GLB asset."""
import argparse
import json
import math
import struct
from pathlib import Path

GLB_JSON = 0x4E4F534A
GLB_BIN = 0x004E4942
COMPONENT_FORMATS = {5121: ("<B", 1), 5123: ("<H", 2), 5125: ("<I", 4)}


def read_glb(path):
    data = Path(path).read_bytes()
    if len(data) < 20:
        raise ValueError("GLB is too short")
    magic, version, declared = struct.unpack_from("<4sII", data, 0)
    if magic != b"glTF" or version != 2 or declared != len(data):
        raise ValueError("Invalid GLB header or declared length")
    offset = 12
    document = binary = None
    while offset + 8 <= len(data):
        length, kind = struct.unpack_from("<II", data, offset)
        offset += 8
        end = offset + length
        if end > len(data):
            raise ValueError("GLB chunk exceeds file bounds")
        chunk = data[offset:end]
        if kind == GLB_JSON:
            if document is not None:
                raise ValueError("Multiple GLB JSON chunks")
            document = json.loads(chunk.decode("utf-8").rstrip(" \x00"))
        elif kind == GLB_BIN:
            if binary is not None:
                raise ValueError("Multiple GLB BIN chunks")
            binary = chunk
        offset = end
    if offset != len(data) or not isinstance(document, dict) or binary is None:
        raise ValueError("GLB must contain one JSON chunk and one BIN chunk")
    return document, binary


def _view(document, binary, index):
    views = document.get("bufferViews", [])
    if type(index) is not int or index < 0 or index >= len(views):
        raise ValueError("Invalid bufferView index")
    view = views[index]
    offset = view.get("byteOffset", 0)
    length = view.get("byteLength")
    if type(offset) is not int or type(length) is not int or offset < 0 or length < 0 or offset + length > len(binary):
        raise ValueError("bufferView is outside the GLB BIN chunk")
    return view, offset, length


def read_vec3_accessor(document, binary, index):
    accessors = document.get("accessors", [])
    if type(index) is not int or index < 0 or index >= len(accessors):
        raise ValueError("Invalid accessor index")
    accessor = accessors[index]
    if accessor.get("componentType") != 5126 or accessor.get("type") != "VEC3":
        raise ValueError("Morph POSITION accessor must be FLOAT VEC3")
    count = accessor.get("count")
    if type(count) is not int or count < 0:
        raise ValueError("Invalid accessor count")
    result = [(0.0, 0.0, 0.0)] * count
    if "bufferView" in accessor:
        view, base, length = _view(document, binary, accessor["bufferView"])
        stride = view.get("byteStride", 12)
        start = base + accessor.get("byteOffset", 0)
        if type(stride) is not int or stride < 12 or start < base or start + max(0, count - 1) * stride + 12 > base + length:
            raise ValueError("Accessor exceeds its bufferView")
        result = [struct.unpack_from("<3f", binary, start + row * stride) for row in range(count)]
    sparse = accessor.get("sparse")
    if sparse:
        sparse_count = sparse.get("count")
        if type(sparse_count) is not int or sparse_count < 0 or sparse_count > count:
            raise ValueError("Invalid sparse accessor count")
        indices = sparse.get("indices", {})
        fmt_info = COMPONENT_FORMATS.get(indices.get("componentType"))
        if not fmt_info:
            raise ValueError("Sparse indices must use an unsigned integer component type")
        fmt, width = fmt_info
        iview, ioffset, ilength = _view(document, binary, indices.get("bufferView"))
        ioffset += indices.get("byteOffset", 0)
        if ioffset < iview.get("byteOffset", 0) or ioffset + sparse_count * width > iview.get("byteOffset", 0) + ilength:
            raise ValueError("Sparse indices exceed their bufferView")
        values = sparse.get("values", {})
        vview, voffset, vlength = _view(document, binary, values.get("bufferView"))
        voffset += values.get("byteOffset", 0)
        stride = vview.get("byteStride", 12)
        if type(stride) is not int or stride < 12 or voffset < vview.get("byteOffset", 0) or voffset + max(0, sparse_count - 1) * stride + 12 > vview.get("byteOffset", 0) + vlength:
            raise ValueError("Sparse values exceed their bufferView")
        previous = -1
        for row in range(sparse_count):
            target = struct.unpack_from(fmt, binary, ioffset + row * width)[0]
            if target <= previous or target >= count:
                raise ValueError("Sparse indices must be strictly increasing and in range")
            previous = target
            result[target] = struct.unpack_from("<3f", binary, voffset + row * stride)
    if any(not all(math.isfinite(value) for value in vector) for vector in result):
        raise ValueError("Morph accessor contains non-finite values")
    return result



def read_numeric_accessor(document, binary, index, expected_type, allowed_components):
    accessors = document.get("accessors", [])
    if type(index) is not int or index < 0 or index >= len(accessors):
        raise ValueError("Invalid attribute accessor index")
    accessor = accessors[index]
    if accessor.get("type") != expected_type:
        raise ValueError("Attribute accessor has unexpected type")
    component_type = accessor.get("componentType")
    if component_type not in allowed_components:
        raise ValueError("Attribute accessor has unsupported component type")
    count = accessor.get("count")
    if type(count) is not int or count < 0:
        raise ValueError("Invalid attribute accessor count")
    formats = {
        5120: ("<b", 1), 5121: ("<B", 1), 5122: ("<h", 2),
        5123: ("<H", 2), 5125: ("<I", 4), 5126: ("<f", 4),
    }
    fmt, width = formats[component_type]
    components = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[expected_type]
    if "bufferView" not in accessor:
        raise ValueError("Skin attribute accessor must have a bufferView")
    view, base, length = _view(document, binary, accessor["bufferView"])
    stride = view.get("byteStride", width * components)
    start = base + accessor.get("byteOffset", 0)
    row_width = width * components
    if type(stride) is not int or stride < row_width or start < base:
        raise ValueError("Invalid skin attribute stride or offset")
    if count and start + (count - 1) * stride + row_width > base + length:
        raise ValueError("Skin attribute accessor exceeds its bufferView")
    rows = [
        struct.unpack_from(fmt[0] + fmt[1:] * components, binary, start + row * stride)
        for row in range(count)
    ]
    if component_type == 5126 and any(
        not math.isfinite(value) for row in rows for value in row
    ):
        raise ValueError("Skin attribute contains non-finite values")
    return accessor, rows


def audit_skin_weights(document, binary, primitive, vertex_count):
    skins = document.get("skins", [])
    if len(skins) != 1:
        raise ValueError("Expected exactly one canonical MHR skin")
    joints = skins[0].get("joints", [])
    if len(joints) != 126 or len(set(joints)) != 126:
        raise ValueError("Canonical MHR skin must contain exactly 126 unique joints")
    nodes = document.get("nodes", [])
    mesh_nodes = [
        node for node in nodes
        if node.get("mesh") == 0 and node.get("skin") == 0
    ]
    if len(mesh_nodes) != 1:
        raise ValueError("Expected exactly one node binding the canonical mesh to skin 0")
    attributes = primitive.get("attributes", {})
    if "JOINTS_0" not in attributes or "WEIGHTS_0" not in attributes:
        raise ValueError("Canonical mesh must contain JOINTS_0 and WEIGHTS_0")
    joint_accessor, joint_rows = read_numeric_accessor(
        document, binary, attributes["JOINTS_0"], "VEC4", {5121, 5123}
    )
    weight_accessor, weight_rows = read_numeric_accessor(
        document, binary, attributes["WEIGHTS_0"], "VEC4", {5126, 5121, 5123}
    )
    if len(joint_rows) != vertex_count or len(weight_rows) != vertex_count:
        raise ValueError("Skin attribute vertex counts do not match POSITION")
    invalid_indices = sum(
        1 for row in joint_rows for value in row if value >= len(joints)
    )
    negative_weights = sum(
        1 for row in weight_rows for value in row if value < -1e-7
    )
    zero_weight_vertices = 0
    non_normalized_vertices = 0
    minimum_sum = float("inf")
    maximum_sum = float("-inf")
    for row in weight_rows:
        total = sum(row)
        minimum_sum = min(minimum_sum, total)
        maximum_sum = max(maximum_sum, total)
        if total <= 1e-8:
            zero_weight_vertices += 1
        if abs(total - 1.0) > 1e-4:
            non_normalized_vertices += 1
    if invalid_indices:
        raise ValueError("JOINTS_0 contains indices outside the 126-joint skin")
    if negative_weights:
        raise ValueError("WEIGHTS_0 contains negative influences")
    if zero_weight_vertices or non_normalized_vertices:
        raise ValueError("WEIGHTS_0 must be nonzero and normalized per vertex")
    inverse_bind_count = None
    if "inverseBindMatrices" in skins[0]:
        accessor = document.get("accessors", [])[skins[0]["inverseBindMatrices"]]
        inverse_bind_count = accessor.get("count")
        if inverse_bind_count != len(joints) or accessor.get("type") != "MAT4":
            raise ValueError("Inverse bind matrix count/type does not match the 126-joint skin")
    return {
        "joint_count": len(joints),
        "mesh_node_bindings": len(mesh_nodes),
        "vertex_count": vertex_count,
        "joint_attribute_component_type": joint_accessor["componentType"],
        "weight_attribute_component_type": weight_accessor["componentType"],
        "joint_indices_out_of_range": invalid_indices,
        "negative_weight_values": negative_weights,
        "zero_weight_vertices": zero_weight_vertices,
        "non_normalized_weight_vertices": non_normalized_vertices,
        "weight_sum_min": minimum_sum,
        "weight_sum_max": maximum_sum,
        "inverse_bind_matrix_count": inverse_bind_count,
        "status": "PASS",
    }


def audit_glb(path):
    document, binary = read_glb(path)
    meshes = document.get("meshes", [])
    if len(meshes) != 1:
        raise ValueError("Expected exactly one canonical MHR mesh")
    primitives = meshes[0].get("primitives", [])
    if len(primitives) != 1:
        raise ValueError("Expected exactly one canonical MHR mesh primitive")
    primitive = primitives[0]
    base_index = primitive.get("attributes", {}).get("POSITION")
    if base_index is None:
        raise ValueError("Base POSITION accessor missing")
    base = read_vec3_accessor(document, binary, base_index)
    skin_report = audit_skin_weights(document, binary, primitive, len(base))
    targets = primitive.get("targets", [])
    names = meshes[0].get("extras", {}).get("targetNames", [])
    if names and len(names) != len(targets):
        raise ValueError("Morph target name count does not match target count")
    rows = []
    for index, target in enumerate(targets):
        if "POSITION" not in target:
            raise ValueError("Morph target %d has no POSITION accessor" % index)
        deltas = read_vec3_accessor(document, binary, target["POSITION"])
        if len(deltas) != len(base):
            raise ValueError("Morph target %d vertex count does not match base mesh" % index)
        magnitudes = [math.sqrt(x*x + y*y + z*z) for x, y, z in deltas]
        rows.append({
            "index": index,
            "name": names[index] if names else None,
            "vertex_count": len(deltas),
            "nonzero_delta_vertices_1e_7": sum(value > 1e-7 for value in magnitudes),
            "max_position_delta": max(magnitudes, default=0.0),
            "rms_position_delta": math.sqrt(sum(value*value for value in magnitudes) / len(magnitudes)) if magnitudes else 0.0,
        })
    return {
        "status": "PASS",
        "source_file": Path(path).name,
        "mesh_count": len(meshes),
        "base_vertex_count": len(base),
        "skin_joint_count": skin_report["joint_count"],
        "skin_weight_validation": skin_report,
        "gltf_morph_target_count": len(targets),
        "blender_shape_key_count_if_basis_is_included": len(targets) + 1,
        "target_names_verified": bool(names),
        "semantic_binding_performed": False,
        "targets": rows,
        "note": "Skin indices and normalized weights are validated read-only. POSITION deltas are inventoried only. Generic target names are not mapped to facial actions; no source geometry, rig, bind pose or weights are modified.",
    }

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    report = audit_glb(args.input)
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({key: value for key, value in report.items() if key != "targets"}, indent=2))


if __name__ == "__main__":
    main()
