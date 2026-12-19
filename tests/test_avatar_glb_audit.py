from __future__ import annotations

import json
import struct
import unittest

from tools.audit_existing_avatar_glb import audit_glb_bytes, parse_glb, accessor_values, AuditError


def make_glb(joint_count=126, materials=True, weight_rows=None, joint_rows=None, target_name='shape_0'):
    binary = bytearray()
    views = []
    accessors = []

    def add_accessor(values, component_type, gltf_type):
        fmt = {5121: "B", 5123: "H", 5126: "f"}[component_type]
        width = {"SCALAR": 1, "VEC3": 3, "VEC4": 4, "MAT4": 16}[gltf_type]
        offset = len(binary)
        for row in values:
            binary.extend(struct.pack("<" + fmt * width, *row))
        views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(binary) - offset})
        accessors.append({
            "bufferView": len(views) - 1,
            "componentType": component_type,
            "count": len(values),
            "type": gltf_type,
        })
        return len(accessors) - 1

    position = add_accessor([(0,0,0),(1,0,0),(0,1,0)], 5126, "VEC3")
    joints = add_accessor(joint_rows or [(0,0,0,0)] * 3, 5121, "VEC4")
    weights = add_accessor(weight_rows or [(1,0,0,0)] * 3, 5126, "VEC4")
    morph = add_accessor([(0,0,0)] * 3, 5126, "VEC3")
    names = [f"joint_{i}" for i in range(joint_count)]
    nodes = [{"name": name, **({"children":[i+1]} if i < joint_count - 1 else {})} for i,name in enumerate(names)]
    nodes.append({"name":"body_mesh","mesh":0,"skin":0})
    skin = {"joints":list(range(joint_count)),"inverseBindMatrices":add_accessor([(1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1)]*joint_count,5126,"MAT4")}
    doc = {
        "asset":{"version":"2.0"},
        "scene":0,"scenes":[{"nodes":[0,joint_count]}],
        "nodes":nodes,
        "skins":[skin],
        "meshes":[{"name":"body_mesh","extras":{"targetNames":[target_name]},"primitives":[{
            "attributes":{"POSITION":position,"JOINTS_0":joints,"WEIGHTS_0":weights},
            "targets":[{"POSITION":morph}]
        }]}],
        "accessors":accessors,"bufferViews":views,"buffers":[{"byteLength":len(binary)}],
        "materials":([{"name":"test_material"}] if materials else [])
    }
    raw_json = json.dumps(doc,separators=(",",":")).encode()
    raw_json += b" " * ((4-len(raw_json)%4)%4)
    raw_bin = bytes(binary) + b"\0" * ((4-len(binary)%4)%4)
    total = 12 + 8 + len(raw_json) + 8 + len(raw_bin)
    return struct.pack("<III",0x46546C67,2,total) + struct.pack("<II",len(raw_json),0x4E4F534A) + raw_json + struct.pack("<II",len(raw_bin),0x004E4942) + raw_bin


def fixtures():
    manifest = {"required_joints":[f"joint_{i}" for i in range(126)]}
    expression_map = {"channels":{"blink":{"indices":[0]}}}
    catalog = {"channels":[{"coefficient_index":0,"shape_key":"shape_0"}]}
    identity = {"profile_id":"automindai_female_primary_v1","identity_lock":True}
    return manifest, expression_map, catalog, identity


class ExistingAvatarGlbAuditTests(unittest.TestCase):
    def test_valid_existing_mhr_glb_passes(self):
        report = audit_glb_bytes(make_glb(), *fixtures())
        self.assertEqual(report["status"], "PASS_WITH_WARNINGS")
        self.assertEqual(report["errors"], [])
        self.assertEqual(report["joint_count"], 126)
        self.assertEqual(report["vertex_count"], 3)
        self.assertEqual(report["morph_target_count"], 1)

    def test_decodes_sparse_morph_accessor_without_base_buffer_view(self):
        binary = bytes([0, 2, 0, 0]) + struct.pack("<ffffff", 1, 2, 3, 4, 5, 6)
        document = {
            "bufferViews": [
                {"buffer": 0, "byteOffset": 0, "byteLength": 2},
                {"buffer": 0, "byteOffset": 4, "byteLength": 24},
            ],
            "accessors": [{
                "componentType": 5126,
                "count": 3,
                "type": "VEC3",
                "sparse": {
                    "count": 2,
                    "indices": {"bufferView": 0, "componentType": 5121},
                    "values": {"bufferView": 1},
                },
            }],
        }
        self.assertEqual(
            accessor_values(document, binary, 0),
            [(1.0, 2.0, 3.0), (0, 0, 0), (4.0, 5.0, 6.0)],
        )

    def test_rejects_sparse_accessor_with_unordered_indices(self):
        binary = bytes([2, 0, 0, 0]) + struct.pack("<ffffff", 1, 2, 3, 4, 5, 6)
        document = {
            "bufferViews": [
                {"buffer": 0, "byteOffset": 0, "byteLength": 2},
                {"buffer": 0, "byteOffset": 4, "byteLength": 24},
            ],
            "accessors": [{
                "componentType": 5126,
                "count": 3,
                "type": "VEC3",
                "sparse": {
                    "count": 2,
                    "indices": {"bufferView": 0, "componentType": 5121},
                    "values": {"bufferView": 1},
                },
            }],
        }
        with self.assertRaises(AuditError):
            accessor_values(document, binary, 0)

    def test_accessor_without_buffer_view_defaults_to_zero_values(self):
        document = {
            "bufferViews": [],
            "accessors": [{"componentType": 5126, "count": 2, "type": "VEC3"}],
        }
        self.assertEqual(accessor_values(document, b"", 0), [(0, 0, 0), (0, 0, 0)])

    def test_rejects_glb_with_corrupt_header(self):
        with self.assertRaises(AuditError):
            parse_glb(b"not-a-glb")

    def test_rejects_wrong_joint_count(self):
        manifest, expression_map, catalog, identity = fixtures()
        report = audit_glb_bytes(make_glb(joint_count=125), manifest, expression_map, catalog, identity)
        self.assertEqual(report["status"], "FAIL")
        self.assertTrue(any("126 unique joint nodes" in error for error in report["errors"]))

    def test_rejects_missing_required_joint(self):
        manifest, expression_map, catalog, identity = fixtures()
        manifest["required_joints"][0] = "missing_joint"
        report = audit_glb_bytes(make_glb(), manifest, expression_map, catalog, identity)
        self.assertEqual(report["status"], "FAIL")
        self.assertTrue(any("missing required MHR joints" in error for error in report["errors"]))

    def test_rejects_unlocked_identity(self):
        manifest, expression_map, catalog, identity = fixtures()
        identity["identity_lock"] = False
        report = audit_glb_bytes(make_glb(), manifest, expression_map, catalog, identity)
        self.assertEqual(report["status"], "FAIL")
        self.assertTrue(any("identity profile" in error for error in report["errors"]))

    def test_rejects_non_normalized_skin_weights(self):
        manifest, expression_map, catalog, identity = fixtures()
        report = audit_glb_bytes(
            make_glb(weight_rows=[(0.5,0,0,0)] * 3),
            manifest, expression_map, catalog, identity,
        )
        self.assertEqual(report["status"], "FAIL")
        self.assertEqual(report["non_normalized_vertex_count"], 3)

    def test_rejects_joint_indices_outside_skin(self):
        manifest, expression_map, catalog, identity = fixtures()
        report = audit_glb_bytes(
            make_glb(joint_rows=[(200,0,0,0)] * 3),
            manifest, expression_map, catalog, identity,
        )
        self.assertEqual(report["status"], "FAIL")
        self.assertEqual(report["invalid_joint_index_count"], 3)

    def test_rejects_missing_semantic_morph_name(self):
        manifest, expression_map, catalog, identity = fixtures()
        report = audit_glb_bytes(
            make_glb(target_name="shape_99"),
            manifest, expression_map, catalog, identity,
        )
        self.assertEqual(report["status"], "FAIL")
        self.assertTrue(any("semantic expression target missing" in error for error in report["errors"]))

    def test_warns_when_materials_are_absent(self):
        manifest, expression_map, catalog, identity = fixtures()
        report = audit_glb_bytes(make_glb(materials=False), manifest, expression_map, catalog, identity)
        self.assertEqual(report["status"], "PASS_WITH_WARNINGS")
        self.assertTrue(any("no materials" in warning for warning in report["warnings"]))


if __name__ == "__main__":
    unittest.main()
