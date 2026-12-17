import ast
from pathlib import Path
SCRIPT = Path(__file__).resolve().parents[1] / "tools" / "import_open_anatomy_skull.py"
def test_skull_import_is_non_destructive_and_pinned():
    source = SCRIPT.read_text(encoding="utf-8")
    tree = ast.parse(source)
    assert "c050aa7b1bc56ceed668199b01ea017341928d7b" in source
    assert 'EXPECTED_KEYS = ("skull", "mandible")' in source
    for invariant in ['"bound_to_mhr":False','"mhr_126_bone_rig_modified":False','"facial_rig_modified":False','"skin_weights_modified":False']:
        assert invariant in source
    assert any(isinstance(node, ast.FunctionDef) and node.name == "main" for node in tree.body)

def test_unreal_static_reference_export_is_present():
    source = SCRIPT.read_text(encoding="utf-8")
    assert 'parser.add_argument("--fbx-output"' in source
    assert 'bpy.ops.export_scene.fbx' in source
    assert '"bound_to_mhr":False' in source

def test_exported_glb_and_fbx_are_reimported_and_topology_is_reported():
    source = SCRIPT.read_text(encoding="utf-8")
    assert "def validate_exported_asset(filepath, kind):" in source
    assert 'bpy.ops.import_scene.gltf' in source
    assert 'bpy.ops.import_scene.fbx' in source
    assert '"zero_area_faces": zero_area_faces' in source
    assert '"export_validation":{"glb":glb_validation,"fbx":fbx_validation}' in source
    assert '"EXPORTED_WITH_TOPOLOGY_WARNINGS"' in source

def test_source_bounds_are_captured_before_export_reimport():
    source = SCRIPT.read_text(encoding="utf-8")
    capture = "bounds_before_export = object_bounds(selected)"
    validate = 'glb_validation = validate_exported_asset(args.output, "GLB")'
    assert capture in source
    assert validate in source
    assert source.index(capture) < source.index(validate)
    assert '"bounds_blender_world":bounds_before_export' in source

def test_export_audit_flags_disconnected_topology_and_zero_area_faces():
    source = SCRIPT.read_text(encoding="utf-8")
    assert 'if topology["connected_components"] > 10:' in source
    assert 'if topology["components_under_10_faces"] > 0:' in source
    assert 'if row["zero_area_faces"] > 0:' in source
    assert '"excessive_disconnected_components"' in source
    assert '"tiny_disconnected_components"' in source

def test_only_zero_area_faces_are_removed_from_derived_reference():
    source = SCRIPT.read_text(encoding="utf-8")
    assert "def remove_degenerate_faces(obj, area_tolerance=1e-15):" in source
    assert "if area <= area_tolerance:" in source
    assert 'bmesh.ops.delete(bm, geom=degenerate, context="FACES")' in source
    assert '"degenerate_faces_removed": degenerate_faces_removed' in source
    assert '"degenerate_faces_removed_from_derived_reference_only":True' in source
    assert '"zero_area_faces_only":True' in source
    assert "The upstream downloaded asset is never modified." in source


def test_component_forensics_reports_each_island_without_mutation():
    source = SCRIPT.read_text(encoding="utf-8")
    assert "def mesh_component_details(obj):" in source
    assert '"component_count": len(components)' in source
    assert '"surface_area_world": sum(world_areas[index] for index in face_indices)' in source
    assert "def polygon_world_areas(obj):" in source
    assert "edge_a.cross(edge_b).length" in source
    assert "zero_area_faces = sum(1 for area in world_areas if area <= 1e-12)" in source
    assert '"bounds_world": {"min": minimum, "max": maximum}' in source
    assert '"centroid_world": center' in source
    assert '"interpretation": "Descriptive geometry only; component size does not establish whether a fragment is anatomical or noise."' in source
    assert '"component_audit": mesh_component_details(obj)' in source
    assert "def mesh_component_face_groups(obj, tolerance=1e-6):" in source
    assert '"connectivity": "shared_geometric_edges"' in source
    assert "for edge in face.edges:" in source
    assert "obj.matrix_world @ vertex.co" in source
    assert "vertices are welded or modified" in source


def test_source_node_audit_json_is_loaded_and_validated(tmp_path):
    import importlib.util
    import json

    spec = importlib.util.spec_from_file_location("open_anatomy_import", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    node = lambda name: {
        "node_name": name,
        "source_node_transform_read_only": True,
    }
    audit = {
        "source_file": "anatomy-female.glb",
        "source_sha256": "a" * 64,
        "nodes": {"skull": node("skull"), "mandible": node("mandible")},
        "coordinate_values_are_source_glTF_values": True,
        "transform_applied_by_audit": False,
    }
    path = tmp_path / "source-node-audit.json"
    path.write_text(json.dumps(audit), encoding="utf-8")
    assert module.read_source_node_transform_audit(path) == audit


def test_source_node_audit_rejects_glb_or_invalid_json(tmp_path):
    import importlib.util
    import pytest

    spec = importlib.util.spec_from_file_location("open_anatomy_import", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    path = tmp_path / "source-node-audit.json"
    path.write_bytes(b"not-json")
    with pytest.raises(ValueError, match="valid UTF-8 JSON or a binary GLB"):
        module.read_source_node_transform_audit(path)



def test_source_node_audit_accepts_original_binary_glb(tmp_path):
    import importlib.util
    import json
    import struct

    spec = importlib.util.spec_from_file_location("open_anatomy_import", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    document = {
        "asset": {"version": "2.0"},
        "scene": 0,
        "nodes": [{"name": "skull"}, {"name": "mandible"}],
    }
    chunk = json.dumps(document, separators=(",", ":")).encode("utf-8")
    chunk += b" " * ((4 - len(chunk) % 4) % 4)
    total_length = 12 + 8 + len(chunk)
    glb = struct.pack("<4sII", b"glTF", 2, total_length)
    glb += struct.pack("<II", len(chunk), 0x4E4F534A) + chunk
    path = tmp_path / "source.glb"
    path.write_bytes(glb)
    audit = module.read_source_node_transform_audit(path)
    assert set(audit["nodes"]) == {"skull", "mandible"}
    assert audit["source_file"] == "source.glb"
    assert audit["transform_applied_by_audit"] is False
