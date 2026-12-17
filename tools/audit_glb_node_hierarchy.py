#!/usr/bin/env python3
"""Read-only audit of GLB scene roots and complete ancestor node transforms."""
import argparse
import hashlib
import json
import struct
from pathlib import Path


def read_glb_json(path):
    data = Path(path).read_bytes()
    if len(data) < 20:
        raise ValueError("GLB is too short")
    magic, version, declared_length = struct.unpack_from("<4sII", data, 0)
    if magic != b"glTF" or version != 2 or declared_length != len(data):
        raise ValueError("Invalid GLB header")
    offset = 12
    while offset + 8 <= len(data):
        length, kind = struct.unpack_from("<II", data, offset)
        offset += 8
        end = offset + length
        if end > len(data):
            raise ValueError("GLB chunk exceeds file length")
        if kind == 0x4E4F534A:
            document = json.loads(data[offset:end].decode("utf-8").rstrip(" \x00"))
            if not isinstance(document, dict):
                raise ValueError("GLB JSON root must be an object")
            return document
        offset = end
    raise ValueError("GLB JSON chunk missing")


def node_transform(index, nodes):
    node = nodes[index]
    return {
        "index": index,
        "name": node.get("name"),
        "mesh_index": node.get("mesh"),
        "matrix": node.get("matrix"),
        "translation": node.get("translation"),
        "rotation": node.get("rotation"),
        "scale": node.get("scale"),
        "authored_transform_representation": "matrix" if "matrix" in node else "TRS/default",
    }


def audit(path):
    doc = read_glb_json(path)
    nodes = doc.get("nodes", [])
    if not isinstance(nodes, list):
        raise ValueError("GLB nodes must be an array")
    parents = {}
    for parent_index, node in enumerate(nodes):
        if not isinstance(node, dict):
            raise ValueError("GLB node %s must be an object" % parent_index)
        children = node.get("children", [])
        if not isinstance(children, list):
            raise ValueError("GLB node %s children must be an array" % parent_index)
        for child in children:
            if type(child) is not int or child < 0 or child >= len(nodes):
                raise ValueError("Invalid child node index %r on node %s" % (child, parent_index))
            if child in parents:
                raise ValueError("Node has multiple parents: %s" % child)
            parents[child] = parent_index

    scene_rows = []
    for index, scene in enumerate(doc.get("scenes", [])):
        if not isinstance(scene, dict):
            raise ValueError("GLB scene %s must be an object" % index)
        roots = scene.get("nodes", [])
        if not isinstance(roots, list):
            raise ValueError("GLB scene %s roots must be an array" % index)
        for root in roots:
            if type(root) is not int or root < 0 or root >= len(nodes):
                raise ValueError("Invalid root node index %r in scene %s" % (root, index))
        scene_rows.append({
            "scene_index": index,
            "name": scene.get("name"),
            "root_nodes": [node_transform(i, nodes) for i in roots],
        })

    targets = {}
    for name in ("skull", "mandible"):
        matches = [i for i, n in enumerate(nodes) if str(n.get("name", "")).casefold() == name]
        if len(matches) != 1:
            raise ValueError("Expected one '%s' node, found %d" % (name, len(matches)))
        idx = matches[0]
        ancestors = []
        visited = {idx}
        cursor = parents.get(idx)
        while cursor is not None:
            if cursor in visited:
                raise ValueError("Cycle detected in GLB node hierarchy at node %s" % cursor)
            visited.add(cursor)
            ancestors.append(node_transform(cursor, nodes))
            cursor = parents.get(cursor)
        root_index = ancestors[-1]["index"] if ancestors else idx
        targets[name] = {
            "node": node_transform(idx, nodes),
            "ancestors_root_to_parent": list(reversed(ancestors)),
            "root_node_index": root_index,
        }
    return {
        "source_file": Path(path).name,
        "source_sha256": hashlib.sha256(Path(path).read_bytes()).hexdigest(),
        "scene_index": doc.get("scene"),
        "scenes": scene_rows,
        "targets": targets,
        "ancestor_transforms_included": True,
        "source_values_read_only": True,
    }


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    report = json.loads(args.report.read_text(encoding="utf-8"))
    report["source_glb_hierarchy_audit"] = audit(args.source)
    args.report.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
