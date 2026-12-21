from pathlib import Path
import trimesh
from tools.audit_stl_component_significance import inspect_stl

def test_disconnected_micro_shell_is_flagged_but_never_repaired(tmp_path):
    large = trimesh.creation.icosphere(subdivisions=5, radius=10)
    tiny = trimesh.creation.icosphere(subdivisions=0, radius=0.001)
    tiny.apply_translation([20, 0, 0])
    combined = trimesh.util.concatenate([large, tiny])
    path = tmp_path / "combined.stl"
    path.write_bytes(combined.export(file_type="stl"))
    report = inspect_stl(path, "combined.stl")
    assert report["connected_components"] == 2
    assert report["components"][1]["triage"] == "TINY_DISCONNECTED_SHELL_CANDIDATE"
    assert report["automatic_repair"] == "PROHIBITED"
    assert report["faces"] == len(large.faces) + len(tiny.faces)

def test_single_closed_mesh_passes_component_screen(tmp_path):
    mesh = trimesh.creation.icosphere(subdivisions=1)
    path = tmp_path / "single.stl"
    path.write_bytes(mesh.export(file_type="stl"))
    report = inspect_stl(path, "single.stl")
    assert report["connected_components"] == 1
    assert report["watertight"] is True
    assert report["automatic_repair"] == "PROHIBITED"

def test_winding_diagnostics_localize_a_single_flipped_face():
    from tools.audit_stl_component_significance import winding_diagnostics
    mesh = trimesh.creation.icosphere(subdivisions=2)
    mesh.faces[0] = mesh.faces[0][::-1]
    result = winding_diagnostics(mesh)
    assert result["same_direction_shared_edges"] == 3
    assert 0 in result["affected_face_indices"]
