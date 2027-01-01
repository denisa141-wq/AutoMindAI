#!/usr/bin/env python3
"""Read-only structural audit for AutoMindAI's mobile MHR GLB eye attachments."""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
from pathlib import Path


COMPONENTS = {
    5120: ("b", 1),
    5121: ("B", 1),
    5122: ("h", 2),
    5123: ("H", 2),
    5125: ("I", 4),
    5126: ("f", 4),
}
TYPE_SIZE = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def fail(message: str) -> None:
    raise SystemExit(f"AUDIT FAIL: {message}")


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def read_glb(path: Path):
    data = path.read_bytes()
    if len(data) < 20:
        fail("GLB is truncated")
    magic, version, declared_length = struct.unpack_from("<III", data, 0)
    if magic != 0x46546C67 or version != 2 or declared_length != len(data):
        fail("Invalid GLB 2.0 header or length")
    offset = 12
    document = None
    binary = None
    while offset < len(data):
        length, chunk_type = struct.unpack_from("<II", data, offset)
        offset += 8
        chunk = data[offset:offset + length]
        if len(chunk) != length:
            fail("Truncated GLB chunk")
        offset += length
        if chunk_type == 0x4E4F534A:
            document = json.loads(chunk.rstrip(b" \x00\r\n"))
        elif chunk_type == 0x004E4942:
            binary = chunk
    if document is None or binary is None:
        fail("GLB must contain JSON and BIN chunks")
    return document, binary


def read_accessor(document, binary, accessor_index):
    accessor = document["accessors"][accessor_index]
    if "sparse" in accessor:
        fail(f"Sparse accessor {accessor_index} is unsupported in this audit")
    view = document["bufferViews"][accessor["bufferView"]]
    code, component_size = COMPONENTS[accessor["componentType"]]
    lanes = TYPE_SIZE[accessor["type"]]
    element_size = component_size * lanes
    stride = view.get("byteStride", element_size)
    base = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
    count = accessor["count"]
    values = []
    fmt = "<" + code * lanes
    for i in range(count):
        start = base + i * stride
        element = struct.unpack_from(fmt, binary, start)
        values.append(element[0] if lanes == 1 else element)
    return values, accessor


def parent_map(nodes):
    parents = {}
    for parent, node in enumerate(nodes):
        for child in node.get("children", []):
            if child in parents:
                fail(f"Node {child} has more than one parent")
            parents[child] = parent
    return parents


def audit(path: Path):
    document, binary = read_glb(path)
    nodes = document.get("nodes", [])
    meshes = document.get("meshes", [])
    skins = document.get("skins", [])
    if len(skins) != 1:
        fail(f"Expected one MHR skin, found {len(skins)}")

    names = {node.get("name"): index for index, node in enumerate(nodes) if node.get("name")}
    for required in ("body_world", "body_mesh", "AutoMindAI_MHR_Eye_Assemblies"):
        if required not in names:
            fail(f"Missing node {required}")
    root = names["body_world"]
    body = names["body_mesh"]
    eyes = names["AutoMindAI_MHR_Eye_Assemblies"]
    parents = parent_map(nodes)
    if parents.get(body) != root or parents.get(eyes) != root:
        fail("Body and eye meshes must both be children of body_world")

    skin = skins[0]
    joint_names = [nodes[index].get("name", "") for index in skin["joints"]]
    if len(joint_names) != 126:
        fail(f"Expected 126 MHR joints, found {len(joint_names)}")
    if joint_names.count("l_eye") != 1 or joint_names.count("r_eye") != 1:
        fail("MHR l_eye / r_eye joints are not unique in the skin")
    left_index = joint_names.index("l_eye")
    right_index = joint_names.index("r_eye")

    body_node = nodes[body]
    eye_node = nodes[eyes]
    if body_node.get("skin") != eye_node.get("skin"):
        fail("Eye assembly and body mesh must use the same MHR skin")
    if len(meshes[body_node["mesh"]]["primitives"][0].get("targets", [])) != 117:
        fail("Body mesh must retain all 117 native MHR morph targets")
    target_names = meshes[body_node["mesh"]].get("extras", {}).get("targetNames", [])
    expected_targets = [f"shape_{i}" for i in range(117)]
    if target_names != expected_targets:
        fail("Native MHR shape_0..shape_116 target names differ or are missing")

    eye_mesh = meshes[eye_node["mesh"]]
    if len(eye_mesh.get("primitives", [])) != 5:
        fail("Expected five material primitives in eye assembly")

    eye_vertex_count = 0
    side_counts = {"l_eye": 0, "r_eye": 0}
    primitive_reports = []
    for primitive_index, primitive in enumerate(eye_mesh["primitives"]):
        attributes = primitive["attributes"]
        if "JOINTS_0" not in attributes or "WEIGHTS_0" not in attributes:
            fail(f"Eye primitive {primitive_index} is not skinned")
        joint_values, joint_accessor = read_accessor(document, binary, attributes["JOINTS_0"])
        weight_values, weight_accessor = read_accessor(document, binary, attributes["WEIGHTS_0"])
        if len(joint_values) != len(weight_values):
            fail(f"Eye primitive {primitive_index} joint/weight counts differ")
        counts = {"l_eye": 0, "r_eye": 0}
        for joints, weights in zip(joint_values, weight_values):
            if len(joints) != 4 or len(weights) != 4:
                fail("Eye skinning must use four-wide JOINTS_0 / WEIGHTS_0")
            total = sum(float(weight) for weight in weights)
            if abs(total - 1.0) > 1e-5:
                fail(f"Eye skin weights do not sum to 1.0 (got {total})")
            nonzero = [(int(joint), float(weight)) for joint, weight in zip(joints, weights) if float(weight) > 1e-6]
            if len(nonzero) != 1 or abs(nonzero[0][1] - 1.0) > 1e-5:
                fail("Each eye vertex must be fully weighted to exactly one eye joint")
            joint_index = nonzero[0][0]
            if joint_index == left_index:
                counts["l_eye"] += 1
            elif joint_index == right_index:
                counts["r_eye"] += 1
            else:
                fail(f"Eye vertex is weighted to unexpected joint {joint_names[joint_index]}")
        if not counts["l_eye"] or not counts["r_eye"]:
            fail(f"Eye primitive {primitive_index} does not include both eye sides")
        for side in side_counts:
            side_counts[side] += counts[side]
        eye_vertex_count += len(joint_values)
        primitive_reports.append({
            "primitive": primitive_index,
            "material": primitive.get("material"),
            "vertex_count": len(joint_values),
            "weights": counts,
        })

    if min(side_counts.values()) <= 0:
        fail("One or both eye sides have no vertices")
    result = {
        "status": "PASS",
        "glb": str(path),
        "bytes": path.stat().st_size,
        "sha256": sha256(path),
        "mhr_bone_count": len(joint_names),
        "mhr_morph_count": len(target_names),
        "body_mesh_node_parent": nodes[parents[body]].get("name"),
        "eye_mesh_node_parent": nodes[parents[eyes]].get("name"),
        "eye_vertex_count": eye_vertex_count,
        "eye_vertex_weights": side_counts,
        "eye_primitives": primitive_reports,
        "eye_skin_names": ["l_eye", "r_eye"],
        "source_body_mesh_modified": False,
    }
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("glb", type=Path)
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    result = audit(args.glb.resolve(strict=True))
    output = json.dumps(result, ensure_ascii=False, indent=2)
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(output + "\n", encoding="utf-8")
    print(output)


if __name__ == "__main__":
    main()
