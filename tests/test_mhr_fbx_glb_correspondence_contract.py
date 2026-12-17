from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools/audit_mhr_fbx_glb_correspondence.py"
WORKFLOW = ROOT / ".github/workflows/mhr-real-fbx-audit.yml"


def test_correspondence_audit_matches_geometry_and_weights_read_only():
    source = SCRIPT.read_text(encoding="utf-8")
    assert "mathutils.kdtree import KDTree" in source
    assert "bpy.ops.import_scene.fbx" in source
    assert "bpy.ops.import_scene.gltf" in source
    assert "mesh.matrix_world @ vertex.co" in source
    assert "group_names = {group.index: group.name for group in mesh.vertex_groups}" in source
    assert "weight_delta(source[\"weights\"][source_index], glb_weights)" in source
    assert "unmatched_source_vertices" in source
    assert "weight_mismatch_vertices" in source
    assert '"source_asset_modified": False' in source
    assert '"glb_asset_modified": False' in source


def test_correspondence_audit_is_run_for_official_mhr_lod0_in_ci():
    workflow = WORKFLOW.read_text(encoding="utf-8")
    assert "tools/audit_mhr_fbx_glb_correspondence.py" in workflow
    assert "mhr_fbx_glb_correspondence.json" in workflow
    assert "--fbx \"$RUNNER_TEMP/mhr/assets/lod0.fbx\"" in workflow
    assert "--glb \"$RUNNER_TEMP/mhr-blender-report/automindai_mhr_primary_126.glb\"" in workflow
    assert 'correspondence.get("status") != "PASS"' in workflow
    assert 'skin.get("max_influences_per_vertex", 0) < 7' in workflow
