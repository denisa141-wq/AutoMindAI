import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from audit_oral_geometry import audit_document, REQUIRED_MESH_NODES


def make_document():
    names = ["c_head", "c_teeth", "c_jaw", "c_tongue0"]
    nodes = [{"name": name, "children": []} for name in names]
    meshes = []
    for role, name in REQUIRED_MESH_NODES.items():
        mesh_index = len(meshes)
        meshes.append({"name": name, "primitives": [{"attributes": {"POSITION": 0}}]})
        parent = "c_jaw" if role in {"lower_teeth", "lower_gums"} else "c_tongue0" if role == "tongue" else "c_teeth"
        parent_index = names.index(parent)
        child_index = len(nodes)
        nodes.append({"name": name, "mesh": mesh_index})
        nodes[parent_index]["children"].append(child_index)
    return {"nodes": nodes, "meshes": meshes, "materials": []}


class OralGeometryAuditTests(unittest.TestCase):
    def test_accepts_required_meshes_and_jaw_parenting(self):
        report = audit_document(make_document())
        self.assertEqual(report["status"], "PASS")
        self.assertTrue(report["checks"]["lower_teeth_and_gums_follow_c_jaw"])

    def test_rejects_missing_lower_teeth(self):
        doc = make_document()
        doc["nodes"] = [node for node in doc["nodes"] if node.get("name") != "AM_Teeth_Lower"]
        report = audit_document(doc)
        self.assertEqual(report["status"], "BLOCKED")
        self.assertIn("lower_teeth", report["missing_or_invalid_mesh_roles"])

    def test_rejects_lower_teeth_attached_to_head(self):
        doc = make_document()
        jaw = next(n for n in doc["nodes"] if n.get("name") == "c_jaw")
        head = next(n for n in doc["nodes"] if n.get("name") == "c_head")
        lower = next(i for i, n in enumerate(doc["nodes"]) if n.get("name") == "AM_Teeth_Lower")
        jaw["children"].remove(lower)
        head["children"].append(lower)
        report = audit_document(doc)
        self.assertFalse(report["checks"]["lower_teeth_and_gums_follow_c_jaw"])


if __name__ == "__main__":
    unittest.main()
