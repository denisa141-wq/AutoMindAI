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
            document = json.loads(chunk.decode("utf-8").rstrip(" \\x00"))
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
        "skin_joint_count": len(document.get("skins", [{}])[0].get("joints", [])) if document.get("skins") else 0,
        "gltf_morph_target_count": len(targets),
        "blender_shape_key_count_if_basis_is_included": len(targets) + 1,
        "target_names_verified": bool(names),
        "semantic_binding_performed": False,
        "targets": rows,
        "note": "POSITION deltas are inventoried only. Generic target names are not mapped to facial actions; no source geometry, rig, bind pose or weights are modified.",
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    report = audit_glb(args.input)
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2) + "\\n", encoding="utf-8")
    print(json.dumps({key: value for key, value in report.items() if key != "targets"}, indent=2))


if __name__ == "__main__":
    main()
