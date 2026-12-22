"""Guard the canonical 126-bone MHR skeleton contract."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_manifest_requires_native_126_bone_primary_skeleton():
    manifest = json.loads((ROOT / "assets/avatar_rig_manifest.json").read_text())
    contract = manifest["primary_skeleton_contract"]
    assert contract["expected_bone_count"] == 126
    assert contract["required_in_primary_runtime"] is True
    assert contract["canonical_asset"] == "automindai_mhr_primary_126.glb"
    assert "retired" in contract["legacy_asset_policy"]
    assert "must not be generated" in contract["legacy_asset_policy"]


def test_native_exporter_enforces_exactly_126_bones():
    source = (ROOT / "tools/export_mhr_primary_rig.py").read_text()
    assert "EXPECTED_BONES = 126" in source
    assert "exported_glb_bone_count" in source
    assert "report[\"exported_glb_bone_count\"] != EXPECTED_BONES" in source


def test_mhr_workflow_runs_native_export_before_upload():
    workflow = (ROOT / ".github/workflows/mhr-real-fbx-audit.yml").read_text()
    assert "tools/export_mhr_primary_rig.py" in workflow
    assert "automindai_mhr_primary_126.glb" in workflow
    assert "mhr_primary_126_report.json" in workflow
    assert "Audit native MHR bind-pose deformation (read-only)" in workflow


def test_native_mhr_bind_pose_audit_remains_in_the_pipeline():
    workflow = (ROOT / ".github/workflows/mhr-real-fbx-audit.yml").read_text()
    assert "Audit native MHR bind-pose deformation (read-only)" in workflow
    assert "tools/audit_mhr_bind_pose.py" in workflow


def test_native_exporter_checks_roundtrip_hierarchy_and_skin_weights():
    source = (ROOT / "tools/export_mhr_primary_rig.py").read_text()
    assert "source_hierarchy" in source
    assert "exported_hierarchy_matches_source" in source
    assert "source_skin_weight_stats" in source
    assert "exported_skin_weight_stats" in source
    assert "no non-zero skin weights" in source


def test_avatar_ci_restores_unit_validators_without_running_legacy_generator():
    workflow = (ROOT / ".github/workflows/avatar-asset-validation.yml").read_text()
    assert "tests/test_validate_avatar_glb.py" in workflow
    assert "tests/test_avatar_production_readiness.py" in workflow
    assert "tests/test_bind_balsam_avatar_morphs.py" in workflow
    job_steps = workflow.split("jobs:", 1)[1]
    assert "tools/create_assistant_glb.py" not in job_steps
    assert "automindai_assistant_female.glb" not in job_steps
    cmake = (ROOT / "CMakeLists.txt").read_text()
    assert "tools/create_assistant_glb.py" not in cmake


def test_exporter_excludes_armature_display_shapes_from_avatar_geometry():
    source = (ROOT / "tools/export_mhr_primary_rig.py").read_text()
    assert "pose_bone.custom_shape = None" in source
    assert "excluded_armature_custom_shapes" in source
    assert "exported_glb_mesh_count" in source
    assert "exported_skin_weight_stats" in source


def test_exporter_removes_detached_armature_display_helpers_before_export():
    source = (ROOT / "tools/export_mhr_primary_rig.py").read_text()
    assert "bpy.data.objects.remove(helper, do_unlink=True)" in source
    assert "removed_armature_display_helpers" in source
    assert "selected_export_objects" in source


def test_exporter_prunes_every_non_avatar_object_before_glb_export():
    source = (ROOT / "tools/export_mhr_primary_rig.py").read_text()
    assert "keep_objects = {rig, *meshes}" in source
    assert "for obj in list(bpy.data.objects)" in source
    assert "bpy.data.objects.remove(obj, do_unlink=True)" in source
    assert "remaining_pre_export_objects" in source
    assert "Unexpected Blender objects remain before canonical MHR export" in source

def test_exporter_validates_glb_payload_without_blender_reimport_helpers():
    source = (ROOT / "tools/export_mhr_primary_rig.py").read_text()
    assert 'magic != b"glTF"' in source
    assert "glb_json.get(\"meshes\", [])" in source
    assert "glb_json.get(\"skins\", [])" in source
    assert "JOINTS_0" in source
    assert "WEIGHTS_0" in source
    assert "validation_method" in source
    assert "bpy.ops.import_scene.gltf" not in source

 
def test_primary_mhr_rig_has_complete_126_bone_display_labels():
    catalog = json.loads((ROOT / "assets/mhr_126_bone_catalog_ru.json").read_text())
    manifest = json.loads((ROOT / "assets/avatar_rig_manifest.json").read_text())
    contract = manifest["primary_skeleton_contract"]
    bones = catalog["bones"]
    names = [bone["name"] for bone in bones]
    assert catalog["expected_bone_count"] == 126
    assert len(bones) == 126
    assert len(set(names)) == 126
    assert manifest["required_joints"] == names
    assert len(manifest["required_joints"]) == 126
    assert manifest["required_nodes"] == []
    assert manifest["required_joints"] == names
    assert len(manifest["required_joints"]) == 126
    assert manifest["required_nodes"] == []
    assert all(bone.get("name_en", "").strip() for bone in bones)
    assert all(bone.get("name_ru", "").strip() for bone in bones)
    assert contract["bone_label_catalog"] == "assets/mhr_126_bone_catalog_ru.json"
    assert contract["bone_label_field"] == "name_en"
    assert "unchanged" in contract["bone_runtime_name_policy"]


def test_native_exporter_embeds_display_labels_without_renaming_bones():
    source = (ROOT / "tools/export_mhr_primary_rig.py").read_text()
    assert "automindai_bone_label" in source
    assert "name_en" in source
    assert "bone_label_coverage" in source
    assert 'node.get("name")' in source
    assert 'node["name"] =' not in source


def test_mhr_import_audit_reports_per_bone_skin_influences():
    source = (ROOT / "tools/blender_import_mhr_fbx.py").read_text()
    assert "def bone_influence_stats(obj, rig):" in source
    assert '"weighted_vertex_count"' in source
    assert '"total_weight"' in source
    assert '"max_vertex_weight"' in source
    assert '"weighted_vertices_local_bounds"' in source
    assert '"bilateral_foot_chain"' in source
    for bone in ("foot", "talocrural", "subtalar", "transversetarsal", "ball"):
        assert f'"{bone}"' in source

def test_facial_surface_preview_contract_requires_all_review_views():
    source = (ROOT / "tools/render_mhr_skeleton_preview.py").read_text()
    required_views = ('"front"', '"left"', '"right"', '"three_quarter"', '"rear"')
    for view in required_views:
        assert view in source
    assert '"facial_surface_views": facial_views' in source
    assert '"facial_surface_meshes": [mesh.name for mesh in face_meshes]' in source
    assert 'No head/jaw weighted surface vertices found for facial preview' in source


def test_mhr_workflow_validates_required_outputs_without_cascading_upload_failures():
    workflow = (ROOT / ".github/workflows/mhr-real-fbx-audit.yml").read_text()
    assert "Verify facial review images and editable MHR GLB exist" in workflow
    assert 'required_views = ("front", "left", "right", "three_quarter", "rear")' in workflow
    assert 'export_report.get("exported_glb_bone_count") != 126' in workflow
    # The validation step is authoritative; artifact upload must not hide its root failure.
    assert workflow.count("if-no-files-found: warn") == 3
    assert "if-no-files-found: error" not in workflow


def test_official_mhr_face_expression_shape_key_catalog_is_complete():
    catalog = json.loads((ROOT / "assets/mhr_face_expression_catalog_v1.json").read_text(encoding="utf-8"))
    channels = catalog["channels"]
    assert catalog["coefficient_count"] == 72
    assert catalog["identity_shape_key_range"] == [0, 44]
    assert catalog["face_expression_shape_key_range"] == [45, 116]
    assert len(channels) == 72
    assert all(row["shape_key"] == f"shape_{45 + row['coefficient_index']}" for row in channels)
    importer = (ROOT / "tools/import_mhr_lods_into_unreal.py").read_text(encoding="utf-8")
    assert "EXPECTED_MHR_FACE_EXPRESSION_SHAPES" in importer
    assert "morph_name_set != expected_morph_name_set" in importer


def test_canonical_mhr_glb_export_preserves_all_source_influences():
    exporter = (ROOT / "tools/export_mhr_primary_rig.py").read_text(encoding="utf-8")
    auditor = (ROOT / "tools/audit_mhr_morph_targets.py").read_text(encoding="utf-8")
    workflow = (ROOT / ".github/workflows/mhr-real-fbx-audit.yml").read_text(encoding="utf-8")
    assert "export_all_influences=True" in exporter
    assert "export_influence_nb=8" in exporter
    assert 'name.startswith("JOINTS_")' in auditor
    assert 'name.startswith("WEIGHTS_")' in auditor
    assert "max_influences_per_vertex" in auditor
    assert "--expected-max-influences 7" in workflow


def test_official_mhr_asset_license_is_required_and_carried_with_glb_artifact():
    workflow = (ROOT / ".github/workflows/mhr-real-fbx-audit.yml").read_text(encoding="utf-8")
    assert 'license="$RUNNER_TEMP/mhr/assets/LICENSE.txt"' in workflow
    assert "MHR_ASSETS_LICENSE.txt" in workflow
    assert "missing its Apache-2.0 LICENSE file" in workflow


def test_mhr_bone_geometry_diagnostics_flags_short_segments_without_editing():
    from types import SimpleNamespace
    from tools.blender_import_mhr_fbx import bone_geometry_diagnostics

    parent = SimpleNamespace(name="root")
    short = SimpleNamespace(
        name="l_foot", parent=parent, children=[], length=0.00005,
        head_local=(0.0, 0.0, 0.0), tail_local=(0.0, 0.0, 0.00005),
        use_connect=True, use_deform=True,
    )
    normal = SimpleNamespace(
        name="l_lowleg", parent=parent, children=[short], length=0.25,
        head_local=(0.0, 0.0, 0.0), tail_local=(0.0, 0.0, 0.25),
        use_connect=False, use_deform=True,
    )
    rig = SimpleNamespace(data=SimpleNamespace(bones=[parent, short, normal]))
    # Include the root's required Bone-like attributes.
    parent.parent = None
    parent.children = [short, normal]
    parent.length = 0.1
    parent.head_local = (0.0, 0.0, 0.0)
    parent.tail_local = (0.0, 0.0, 0.1)
    parent.use_connect = False
    parent.use_deform = False

    result = bone_geometry_diagnostics(rig)
    assert result["bone_count"] == 3
    assert result["short_segment_names"] == ["l_foot"]
    assert result["bones"][1]["parent"] == "root"
    assert result["bones"][1]["short_segment_review_flag"] is True
    assert result["bones"][2]["short_segment_review_flag"] is False
    assert result["policy"].startswith("Short segments are review flags")
    assert short.length == 0.00005  # diagnostic is read-only


def test_mhr_bone_geometry_diagnostics_keeps_scene_units_unqualified():
    from types import SimpleNamespace
    from tools.blender_import_mhr_fbx import bone_geometry_diagnostics

    bone = SimpleNamespace(
        name="root", parent=None, children=[], length=0.0,
        head_local=(0.0, 0.0, 0.0), tail_local=(0.0, 0.0, 0.0),
        use_connect=False, use_deform=False,
    )
    result = bone_geometry_diagnostics(SimpleNamespace(data=SimpleNamespace(bones=[bone])))
    assert result["length_unit"] == "Blender scene units; physical unit not asserted"
    assert result["short_segment_names"] == ["root"]
