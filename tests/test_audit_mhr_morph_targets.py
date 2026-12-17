import json
import struct

import pytest

from tools.audit_mhr_morph_targets import audit_glb


def make_glb(path, sparse_indices=(1, 2), include_second_set=False, duplicate_second_joint=False):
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
    joints = add(struct.pack("<12H", *(0, 1, 2, 3) * 3))
    if include_second_set:
        first_weights = (0.25, 0.2, 0.15, 0.1) * 3
        second_joint = 0 if duplicate_second_joint else 4
        joints_1 = add(struct.pack("<12H", *(second_joint, 5, 6, 7) * 3))
        weights_1 = add(struct.pack("<12f", *(0.3, 0.0, 0.0, 0.0) * 3))
    else:
        first_weights = (0.4, 0.3, 0.2, 0.1) * 3
    weights = add(struct.pack("<12f", *first_weights))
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
            "attributes": {"POSITION": 0, "JOINTS_0": 2, "WEIGHTS_0": 3}, "targets": [{"POSITION": 1}],
        }]}],
        "nodes": [{"mesh": 0, "skin": 0}],
        "skins": [{"joints": list(range(126))}],
    }
    if include_second_set:
        doc["meshes"][0]["primitives"][0]["attributes"]["JOINTS_1"] = 4
        doc["meshes"][0]["primitives"][0]["attributes"]["WEIGHTS_1"] = 5
        doc["accessors"].extend([
            {"bufferView": joints_1, "componentType": 5123, "count": 3, "type": "VEC4"},
            {"bufferView": weights_1, "componentType": 5126, "count": 3, "type": "VEC4"},
        ])
    encoded = json.dumps(doc, separators=(",", ":")).encode()
    encoded += b" " * ((4 - len(encoded) % 4) % 4)
    binary.extend(b"\0" * ((4 - len(binary) % 4) % 4))
    json_chunk = struct.pack("<II", len(encoded), 0x4E4F534A) + encoded
    bin_chunk = struct.pack("<II", len(binary), 0x004E4942) + binary
    total = 12 + len(json_chunk) + len(bin_chunk)
    path.write_bytes(struct.pack("<4sII", b"glTF", 2, total) + json_chunk + bin_chunk)


def test_sparse_morph_inventory_counts_basis_separately(tmp_path):
    source = tmp_path / "fixture.glb"
    make_glb(source)
    result = audit_glb(source)
    assert result["base_vertex_count"] == 3
    assert result["skin_joint_count"] == 126
    assert result["gltf_morph_target_count"] == 1
    assert result["blender_shape_key_count_if_basis_is_included"] == 2
    assert result["targets"][0]["nonzero_delta_vertices_1e_7"] == 1
    assert result["semantic_binding_performed"] is False


def test_sparse_indices_must_be_sorted_and_in_range(tmp_path):
    source = tmp_path / "bad.glb"
    make_glb(source, sparse_indices=(2, 1))
    with pytest.raises(ValueError, match="strictly increasing"):
        audit_glb(source)


def test_all_joint_weight_sets_are_combined_and_preserved(tmp_path):
    source = tmp_path / "multi-influence.glb"
    make_glb(source, include_second_set=True)
    result = audit_glb(source, expected_max_influences=5)
    skin = result["skin_weight_validation"]
    assert skin["joint_attribute_sets"] == ["JOINTS_0", "JOINTS_1"]
    assert skin["weight_attribute_sets"] == ["WEIGHTS_0", "WEIGHTS_1"]
    assert skin["max_influences_per_vertex"] == 5
    assert skin["non_normalized_weight_vertices"] == 0
    assert skin["duplicate_joint_influences"] == 0


def test_audit_rejects_truncated_source_influence_count(tmp_path):
    source = tmp_path / "truncated.glb"
    make_glb(source)
    with pytest.raises(ValueError, match="source requires at least 7"):
        audit_glb(source, expected_max_influences=7)


def test_audit_rejects_duplicate_joint_across_influence_sets(tmp_path):
    source = tmp_path / "duplicate.glb"
    make_glb(source, include_second_set=True, duplicate_second_joint=True)
    with pytest.raises(ValueError, match="repeats a joint"):
        audit_glb(source)
