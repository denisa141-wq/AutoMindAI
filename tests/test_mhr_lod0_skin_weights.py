import json
import struct

import pytest

from tools.audit_mhr_morph_targets import audit_glb


def make_glb(path, sparse_indices=(1, 2), weight_rows=None, joint_rows=None):
    binary = bytearray()
    views = []

    def add(payload):
        while len(binary) % 4:
            binary.append(0)
        offset = len(binary)
        binary.extend(payload)
        views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(payload)})
        return len(views) - 1

    base = add(struct.pack("<9f", 0, 0, 0, 1, 0, 0, 0, 1, 0))
    indices = add(b"".join(struct.pack("<B", value) for value in sparse_indices))
    values = add(struct.pack("<6f", 0, 0, 0, 0.1, 0, 0))
    if joint_rows is None:
        joint_rows = [(0, 1, 2, 3)] * 3
    if weight_rows is None:
        weight_rows = [(0.4, 0.3, 0.2, 0.1)] * 3
    joints = add(b"".join(struct.pack("<4H", *row) for row in joint_rows))
    weights = add(b"".join(struct.pack("<4f", *row) for row in weight_rows))
    doc = {
        "asset": {"version": "2.0"},
        "buffers": [{"byteLength": len(binary)}],
        "bufferViews": views,
        "accessors": [
            {"bufferView": base, "componentType": 5126, "count": 3, "type": "VEC3"},
            {"componentType": 5126, "count": 3, "type": "VEC3", "sparse": {
                "count": 2,
                "indices": {"bufferView": indices, "componentType": 5121},
                "values": {"bufferView": values},
            }},
            {"bufferView": joints, "componentType": 5123, "count": 3, "type": "VEC4"},
            {"bufferView": weights, "componentType": 5126, "count": 3, "type": "VEC4"},
        ],
        "meshes": [{"extras": {"targetNames": ["shape_0"]}, "primitives": [{
            "attributes": {"POSITION": 0, "JOINTS_0": 2, "WEIGHTS_0": 3},
            "targets": [{"POSITION": 1}],
        }]}],
        "nodes": [{"mesh": 0, "skin": 0}],
        "skins": [{"joints": list(range(126))}],
    }
    encoded = json.dumps(doc, separators=(",", ":")).encode()
    encoded += b" " * ((4 - len(encoded) % 4) % 4)
    binary.extend(b"\\0" * ((4 - len(binary) % 4) % 4))
    json_chunk = struct.pack("<II", len(encoded), 0x4E4F534A) + encoded
    bin_chunk = struct.pack("<II", len(binary), 0x004E4942) + binary
    total = 12 + len(json_chunk) + len(bin_chunk)
    path.write_bytes(struct.pack("<4sII", b"glTF", 2, total) + json_chunk + bin_chunk)


def test_sparse_morph_inventory_and_native_skin_contract(tmp_path):
    source = tmp_path / "fixture.glb"
    make_glb(source)
    result = audit_glb(source)
    assert result["base_vertex_count"] == 3
    assert result["skin_joint_count"] == 126
    assert result["skin_weight_validation"]["status"] == "PASS"
    assert result["skin_weight_validation"]["non_normalized_weight_vertices"] == 0
    assert result["gltf_morph_target_count"] == 1
    assert result["blender_shape_key_count_if_basis_is_included"] == 2
    assert result["targets"][0]["nonzero_delta_vertices_1e_7"] == 1
    assert result["semantic_binding_performed"] is False


def test_sparse_indices_must_be_sorted_and_in_range(tmp_path):
    source = tmp_path / "bad.glb"
    make_glb(source, sparse_indices=(2, 1))
    with pytest.raises(ValueError, match="strictly increasing"):
        audit_glb(source)


def test_skin_weights_must_be_normalized_per_vertex(tmp_path):
    source = tmp_path / "bad-weights.glb"
    make_glb(source, weight_rows=[(0.5, 0.3, 0.1, 0.0)] * 3)
    with pytest.raises(ValueError, match="normalized per vertex"):
        audit_glb(source)


def test_skin_joint_indices_must_fit_native_126_joint_skin(tmp_path):
    source = tmp_path / "bad-joints.glb"
    make_glb(source, joint_rows=[(0, 1, 2, 126)] * 3)
    with pytest.raises(ValueError, match="outside the 126-joint"):
        audit_glb(source)
