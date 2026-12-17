"""Contract tests for the pinned Open Anatomy 3D import manifest."""
import json
import importlib.util
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MANIFEST_PATH = ROOT / "assets" / "open_anatomy_source_manifest.json"
IMPORTER_PATH = ROOT / "tools" / "import_open_anatomy_skull.py"
_SPEC = importlib.util.spec_from_file_location("import_open_anatomy_skull", IMPORTER_PATH)
_IMPORTER = importlib.util.module_from_spec(_SPEC)
_SPEC.loader.exec_module(_IMPORTER)


def test_open_anatomy_source_is_pinned_and_attributed():
    manifest = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))
    source = manifest["source"]
    assert source["repository"] == "https://github.com/MervinR07/open-anatomy-3d"
    assert source["pinned_commit"] == "c050aa7b1bc56ceed668199b01ea017341928d7b"
    assert source["license"] == "CC-BY-4.0"
    assert source["attribution_file"] == "packages/open-anatomy-3d/ATTRIBUTION.md"


def test_both_model_variants_and_meshopt_requirement_are_declared():
    manifest = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))
    models = manifest["models"]
    assert models["male"]["source_size_bytes"] == 7614076
    assert models["female"]["source_size_bytes"] == 8134732
    assert manifest["format"]["gltf_version"] == "2.0"
    assert manifest["format"]["mesh_compression_extension"] == "EXT_meshopt_compression"


def test_anatomy_catalog_counts_and_required_bones_are_consistent():
    manifest = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))
    catalog = manifest["catalog"]
    assert catalog["structure_count"] == sum(catalog["system_counts"].values()) == 147
    required = set(catalog["required_skeleton_keys"])
    assert len(required) == 27
    assert {"skull", "mandible", "spine_cervical", "spine_thoracic",
            "spine_lumbar", "ribs_l", "ribs_r", "sternum", "pelvis"} <= required
    assert {"humerus_l", "humerus_r", "femur_l", "femur_r",
            "hand_l", "hand_r", "foot_l", "foot_r"} <= required


def test_importer_records_source_node_transform_provenance_without_applying_it():
    source = (ROOT / "tools" / "import_open_anatomy_skull.py").read_text(encoding="utf-8")
    assert "def object_transform_audit(obj):" in source
    for field in ("matrix_basis", "matrix_local", "matrix_parent_inverse",
                  "matrix_world", "parent_chain", "dimensions_world"):
        assert f'"{field}"' in source
    assert '"capture_stage": "after_gltf_import_before_export"' in source
    assert '"transform_applied_by_audit": False' in source
    assert '"transform_audit": object_transform_audit(obj)' in source



def test_source_glb_node_transform_audit_reads_authored_hierarchy_without_mutation(tmp_path):
    nodes = [
        {"name": "skeleton", "children": [1, 2]},
        {"name": "skull", "mesh": 0, "translation": [0.1, 0.2, 0.3], "scale": [0.5, 0.5, 0.5]},
        {"name": "mandible", "mesh": 1, "translation": [0.0, -0.2, -0.3], "rotation": [0, 0, 0, 1], "scale": [0.25, 0.25, 0.25]},
    ]
    document = {"asset": {"version": "2.0"}, "scene": 0, "nodes": nodes}
    payload = json.dumps(document, separators=(",", ":")).encode("utf-8")
    payload += b" " * ((4 - len(payload) % 4) % 4)
    chunk = struct.pack("<II", len(payload), 0x4E4F534A) + payload
    glb = struct.pack("<4sII", b"glTF", 2, 12 + len(chunk)) + chunk
    source = tmp_path / "source.glb"
    source.write_bytes(glb)
    before = source.read_bytes()

    audit = _IMPORTER.source_glb_node_transform_audit(source)

    assert audit["nodes"]["skull"]["translation"] == [0.1, 0.2, 0.3]
    assert audit["nodes"]["skull"]["scale"] == [0.5, 0.5, 0.5]
    assert audit["nodes"]["mandible"]["translation"] == [0.0, -0.2, -0.3]
    assert audit["nodes"]["mandible"]["parent_chain_root_to_parent"] == [{"index": 0, "name": "skeleton"}]
    assert audit["transform_applied_by_audit"] is False
    assert source.read_bytes() == before



def test_source_glb_node_transform_audit_rejects_cycles(tmp_path):
    nodes = [
        {"name": "skeleton", "children": [1]},
        {"name": "skull", "children": [0, 2]},
        {"name": "mandible"},
    ]
    document = {"asset": {"version": "2.0"}, "nodes": nodes}
    payload = json.dumps(document, separators=(",", ":")).encode("utf-8")
    payload += b" " * ((4 - len(payload) % 4) % 4)
    chunk = struct.pack("<II", len(payload), 0x4E4F534A) + payload
    glb = struct.pack("<4sII", b"glTF", 2, 12 + len(chunk)) + chunk
    source = tmp_path / "cyclic-source.glb"
    source.write_bytes(glb)

    import pytest
    with pytest.raises(ValueError, match="Cycle detected"):
        _IMPORTER.source_glb_node_transform_audit(source)


def test_source_glb_node_transform_audit_rejects_invalid_child_indices(tmp_path):
    nodes = [
        {"name": "skeleton", "children": [999]},
        {"name": "skull"},
        {"name": "mandible"},
    ]
    document = {"asset": {"version": "2.0"}, "nodes": nodes}
    payload = json.dumps(document, separators=(",", ":")).encode("utf-8")
    payload += b" " * ((4 - len(payload) % 4) % 4)
    chunk = struct.pack("<II", len(payload), 0x4E4F534A) + payload
    glb = struct.pack("<4sII", b"glTF", 2, 12 + len(chunk)) + chunk
    source = tmp_path / "invalid-child.glb"
    source.write_bytes(glb)

    import pytest
    with pytest.raises(ValueError, match="Invalid child node index"):
        _IMPORTER.source_glb_node_transform_audit(source)


def test_import_policy_is_non_destructive_and_requires_runtime_validation():
    policy = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))["integration_policy"]
    assert policy["preserve_existing_automindai_rig"] is True
    assert policy["do_not_replace_existing_skeleton_automatically"] is True
    assert policy["require_meshopt_import_validation"] is True
    assert policy["require_blender_visual_validation"] is True
    assert policy["require_unreal_5_6_win64_validation"] is True

if __name__ == "__main__":
    test_open_anatomy_source_is_pinned_and_attributed()
    test_both_model_variants_and_meshopt_requirement_are_declared()
    test_anatomy_catalog_counts_and_required_bones_are_consistent()
    test_import_policy_is_non_destructive_and_requires_runtime_validation()
    print("Open Anatomy manifest contract checks passed.")
