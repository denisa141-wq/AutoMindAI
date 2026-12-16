"""Contract tests for read-only GLB ancestor transform provenance."""
import json
import struct
import tempfile
import unittest
from pathlib import Path

from tools.audit_glb_node_hierarchy import audit


class GlbHierarchyAuditTests(unittest.TestCase):
    def test_records_scene_roots_and_complete_ancestor_transforms(self):
        document = {
            "asset": {"version": "2.0"},
            "scene": 0,
            "scenes": [{"name": "Scene", "nodes": [0]}],
            "nodes": [
                {"name": "skeleton", "translation": [1, 2, 3], "scale": [2, 2, 2], "children": [1, 2]},
                {"name": "skull", "mesh": 0, "translation": [0.1, 0.2, 0.3]},
                {"name": "mandible", "mesh": 1, "matrix": [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -0.2, -0.3, 1]},
            ],
        }
        payload = json.dumps(document, separators=(",", ":")).encode()
        payload += b" " * ((4 - len(payload) % 4) % 4)
        chunk = struct.pack("<II", len(payload), 0x4E4F534A) + payload
        glb = struct.pack("<4sII", b"glTF", 2, 12 + len(chunk)) + chunk
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "fixture.glb"
            path.write_bytes(glb)
            before = path.read_bytes()
            result = audit(path)
            self.assertEqual(result["targets"]["skull"]["ancestors_root_to_parent"][0]["translation"], [1, 2, 3])
            self.assertEqual(result["targets"]["mandible"]["node"]["authored_transform_representation"], "matrix")
            self.assertEqual(result["scenes"][0]["root_nodes"][0]["name"], "skeleton")
            self.assertEqual(path.read_bytes(), before)
            self.assertTrue(result["source_values_read_only"])


if __name__ == "__main__":
    unittest.main()
