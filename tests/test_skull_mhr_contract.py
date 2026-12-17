import importlib.util
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("skull_validator", ROOT / "tools" / "validate_skull_mhr_calibration_report.py")
validator = importlib.util.module_from_spec(spec)
spec.loader.exec_module(validator)

I = [[1,0,0,0],[0,1,0,0],[0,0,1,0],[0,0,0,1]]
def bounds():
    return {"min":[-1.,-1.,-1.],"max":[1.,1.,1.],"dimensions":[2.,2.,2.]}

def scene():
    joint={"rest_world_matrix":I,"head_world":[0,0,0],"tail_world":[0,0,1]}
    return {"schema_version":1,"status":"MEASUREMENT_SCENE_BUILT_NO_ATTACHMENT",
      "mhr":{"joint_count":126,"required_joints":{"c_head":joint,"c_jaw":joint}},
      "skull_reference":{"meshes":[
        {"name":"skull","vertices":100,"polygons":120,"bounds_world":bounds()},
        {"name":"mandible","vertices":20,"polygons":24,"bounds_world":bounds()}]},
      "attachment":{"cranium_target":"c_head","mandible_target":"c_jaw","transforms_calibrated":False,
        "objects_parented":False,"weights_transferred":False,"meshes_welded":False},
      "validation":{"mhr_126_immutable_contract":"PASS","separate_nonempty_skull_and_mandible":"PASS",
        "neutral_alignment":"PENDING_REVIEW","jaw_articulation":"PENDING","ue56_runtime":"PENDING"}}

def import_report():
    glb=[{"name":"skull","vertices":21162,"faces":26372,"status":"REVIEW_REQUIRED"},
         {"name":"mandible","vertices":750,"faces":1296,"status":"PASS"}]
    fbx=[{"name":"skull","vertices":19941,"faces":26372,"status":"REVIEW_REQUIRED"},
         {"name":"mandible","vertices":747,"faces":1296,"status":"PASS"}]
    return {"status":"EXPORTED_WITH_TOPOLOGY_WARNINGS","source_commit":"c050aa7b1bc56ceed668199b01ea017341928d7b",
      "license":"CC BY 4.0","attribution_required":True,
      "integration_policy":{"mhr_126_bone_rig_modified":False,"skin_weights_modified":False},
      "export_validation":{"glb":{"mesh_count":2,"meshes":glb},"fbx":{"mesh_count":2,"meshes":fbx}}}

def config():
    return {"schema_version":1,"status":"pending_calibration","target_rig":{"joint_count":126,"immutable":True},
      "meshes":{"cranium":{"attachment_joint":"c_head","transform_status":"pending","local_matrix":None,"matrix_source":None},
        "mandible":{"attachment_joint":"c_jaw","transform_status":"pending","local_matrix":None,"matrix_source":None}},
      "calibration":{"status":"pending","landmarks":[]},
      "articulation":{"skull_and_mandible_welded":False,"skin_weights_transferred":False}}

class SkullContractTests(unittest.TestCase):

    def test_preview_builder_renders_anatomy_without_skin_occlusion(self):
        source = (ROOT / "tools" / "build_skull_mhr_calibration_scene.py").read_text(encoding="utf-8")
        self.assertIn('obj.hide_render = True', source)
        self.assertIn('"isolated_anatomy_with_native_joint_markers"', source)
        self.assertIn('allowed_render_objects = {cranium, mandible, key, fill, camera}', source)
        self.assertIn('for obj, was_hidden in scene_visibility_state:', source)
        self.assertIn('"c_head"', source)
        self.assertIn('"c_jaw"', source)
        self.assertIn('combined_bounds_world', source)
        self.assertIn('point_to_object_bounds_distance', source)
        self.assertIn('point_to_surface_diagnostic', source)
        self.assertIn('BVHTree.FromPolygons', source)
        self.assertIn('world_vertices = [evaluated.matrix_world @ vertex.co for vertex in mesh.vertices]', source)
        self.assertIn('nearest_surface_point_world', source)
        self.assertIn('alignment_diagnostics', source)
        self.assertIn('scene.view_settings.exposure = -0.8', source)
        self.assertIn('scene_visibility_state = [(obj, bool(obj.hide_render)) for obj in list(scene.objects)]', source)
        self.assertIn('original_materials = {', source)
        self.assertIn('for obj, materials in original_materials.items():', source)
        self.assertIn('obj.data.materials.append(source_material)', source)

    def test_preview_lighting_tracks_camera_and_reports_imported_world_scale(self):
        source = (ROOT / "tools" / "build_skull_mhr_calibration_scene.py").read_text(encoding="utf-8")
        self.assertIn("camera_basis = camera.rotation_euler.to_matrix()", source)
        self.assertIn("key.location = camera.location + camera_right", source)
        self.assertIn("fill.location = camera.location - camera_right", source)
        self.assertIn('"world_scale": vector(o.matrix_world.to_scale())', source)
        self.assertIn('"attachment_created": False, "bindings": None', source)
        self.assertIn('"attachment_mode": "none_measurement_only"', source)
        self.assertIn('"attachment_targets_intent": {"skull": "c_head", "mandible": "c_jaw"}', source)
        self.assertIn('"jaw_pivot_validation": "REVIEW_REQUIRED_MISMATCH" if jaw_surface["distance_m"] > 0.01 else "PENDING_REVIEW"', source)
        self.assertIn('"jaw_pivot_surface_distance_m": jaw_surface["distance_m"]', source)
        self.assertIn('"automatic_bone_orientation": False', source)
        self.assertIn('"automatic_bone_orientation": False', source[source.index("FBX_IMPORT_SETTINGS"):source.index("def scene_unit_settings")])
        self.assertIn('report = {"schema_version": 6,', source)
        self.assertIn('"armature_object_transform": {"matrix_world": matrix_rows(rig.matrix_world)', source)
        self.assertIn('"head_armature_local": vector(b.head_local)', source)
        self.assertNotIn('"attachment_created": True', source)

    def test_schema_v3_records_and_validates_mhr_import_coordinate_frame(self):
        r = scene()
        r["schema_version"] = 3
        for key in ("joint_signature_sha256", "skin_weight_signature_sha256", "mesh_geometry_signature_sha256"):
            r["mhr"][key] = "a" * 64
        r["validation"].update({
            "mhr_joint_signature_stable_during_import": "PASS",
            "mhr_skin_weights_stable_during_import": "PASS",
            "mhr_mesh_geometry_stable_during_import": "PASS",
        })
        r["mhr"]["fbx_import"] = {
            "operator": "bpy.ops.import_scene.fbx",
            "use_anim": False,
            "automatic_bone_orientation": False,
        }
        r["mhr"]["armature_object_transform"] = {
            "matrix_world": I,
            "matrix_basis": I,
            "location": [0.0, 0.0, 0.0],
            "rotation_euler": [0.0, 0.0, 0.0],
            "scale": [1.0, 1.0, 1.0],
        }
        for joint in r["mhr"]["required_joints"].values():
            joint["head_armature_local"] = [0.0, 0.0, 0.0]
            joint["tail_armature_local"] = [0.0, 0.0, 1.0]
        validator.validate_scene_report(r)
        r["mhr"]["fbx_import"]["automatic_bone_orientation"] = True
        with self.assertRaises(validator.ValidationError):
            validator.validate_scene_report(r)

    def test_schema_v4_pins_fbx_coordinate_settings_and_scene_units(self):
        r = scene()
        r["schema_version"] = 4
        for key in ("joint_signature_sha256", "skin_weight_signature_sha256", "mesh_geometry_signature_sha256"):
            r["mhr"][key] = "a" * 64
        r["validation"].update({
            "mhr_joint_signature_stable_during_import": "PASS",
            "mhr_skin_weights_stable_during_import": "PASS",
            "mhr_mesh_geometry_stable_during_import": "PASS",
        })
        settings = {
            "use_manual_orientation": False, "axis_forward": "-Z", "axis_up": "Y",
            "global_scale": 1.0, "bake_space_transform": False, "use_anim": False,
            "ignore_leaf_bones": False, "force_connect_children": False,
            "automatic_bone_orientation": False, "primary_bone_axis": "Y",
            "secondary_bone_axis": "X", "use_prepost_rot": True,
        }
        r["mhr"]["fbx_import"] = {
            "operator": "bpy.ops.import_scene.fbx", "settings": settings,
            "operator_rna_properties": list(settings),
            "axis_source": "embedded_fbx_global_settings",
            "manual_axis_override_applied": False,
            "embedded_axis_unit_metadata": {
                "fbx_version": 7400, "unit_scale_factor": 1.0, "original_unit_scale_factor": 1.0,
                "front_axis": 1, "front_axis_sign": 1, "up_axis": 2, "up_axis_sign": 1,
                "coord_axis": 0, "coord_axis_sign": 1,
            },
        }
        r["mhr"]["scene_unit_settings"] = {
            "before_import": {"system": "NONE", "scale_length": 1.0, "length_unit": "ADAPTIVE", "system_rotation": "DEGREES"},
            "after_import": {"system": "NONE", "scale_length": 1.0, "length_unit": "ADAPTIVE", "system_rotation": "DEGREES"},
        }
        r["mhr"]["armature_object_transform"] = {
            "matrix_world": I, "matrix_basis": I, "location": [0.0, 0.0, 0.0],
            "rotation_euler": [0.0, 0.0, 0.0], "scale": [1.0, 1.0, 1.0],
        }
        for joint in r["mhr"]["required_joints"].values():
            joint["head_armature_local"] = [0.0, 0.0, 0.0]
            joint["tail_armature_local"] = [0.0, 0.0, 1.0]
        validator.validate_scene_report(r)
        r["mhr"]["fbx_import"]["settings"]["global_scale"] = 0.01
        with self.assertRaises(validator.ValidationError):
            validator.validate_scene_report(r)

    def test_builder_renders_complete_anatomical_review_view_set(self):
        source = (ROOT / "tools" / "build_skull_mhr_calibration_scene.py").read_text(encoding="utf-8")
        for view in ("front", "rear", "left", "right", "top", "bottom",
                     "three_quarter_left", "three_quarter_right"):
            self.assertIn(f'"{view}": Vector(', source)
        self.assertIn('f"skull_mhr_{view}.png"', source)

    def test_builder_records_complete_native_mhr_126_joint_inventory(self):
        source = (ROOT / "tools" / "build_skull_mhr_calibration_scene.py").read_text(encoding="utf-8")
        self.assertIn('for b in sorted(rig.data.bones, key=lambda item: item.name):', source)
        self.assertIn('"use_deform": bool(b.use_deform)', source)
        self.assertIn('"length_armature_local": float(b.length)', source)
        self.assertIn('"head_world": vector(rig.matrix_world @ b.head_local)', source)
        self.assertIn('"tail_world": vector(rig.matrix_world @ b.tail_local)', source)
        self.assertIn('if len(rig.data.bones) != 126:', source)

    def test_schema_v5_requires_complete_126_joint_inventory(self):
        r = scene()
        r["schema_version"] = 5
        r["mhr"]["joints"] = {}
        for index in range(126):
            name = "c_head" if index == 0 else ("c_jaw" if index == 1 else f"joint_{index:03d}")
            r["mhr"]["joints"][name] = {
                "parent": None if index == 0 else "c_head",
                "use_deform": True,
                "length_armature_local": 0.1,
                "rest_world_matrix": I,
                "head_armature_local": [0.0, 0.0, 0.0],
                "tail_armature_local": [0.0, 0.0, 0.1],
                "head_world": [0.0, 0.0, 0.0],
                "tail_world": [0.0, 0.0, 0.1],
            }
        r["mhr"]["required_joints"] = r["mhr"]["joints"]
        for key in ("joint_signature_sha256", "skin_weight_signature_sha256", "mesh_geometry_signature_sha256"):
            r["mhr"][key] = "a" * 64
        r["validation"].update({
            "mhr_joint_signature_stable_during_import": "PASS",
            "mhr_skin_weights_stable_during_import": "PASS",
            "mhr_mesh_geometry_stable_during_import": "PASS",
        })
        settings = {
            "use_manual_orientation": False, "axis_forward": "-Z", "axis_up": "Y",
            "global_scale": 1.0, "bake_space_transform": False, "use_anim": False,
            "ignore_leaf_bones": False, "force_connect_children": False,
            "automatic_bone_orientation": False, "primary_bone_axis": "Y",
            "secondary_bone_axis": "X", "use_prepost_rot": True,
        }
        r["mhr"]["fbx_import"] = {
            "operator": "bpy.ops.import_scene.fbx", "settings": settings,
            "operator_rna_properties": list(settings), "axis_source": "embedded_fbx_global_settings",
            "manual_axis_override_applied": False,
            "embedded_axis_unit_metadata": {
                "fbx_version": 7700, "unit_scale_factor": 1.0, "original_unit_scale_factor": 1.0,
                "front_axis": 2, "front_axis_sign": 1, "up_axis": 1, "up_axis_sign": 1,
                "coord_axis": 0, "coord_axis_sign": 1,
            },
        }
        r["mhr"]["scene_unit_settings"] = {
            "before_import": {"system": "NONE", "scale_length": 1.0, "length_unit": "ADAPTIVE", "system_rotation": "DEGREES"},
            "after_import": {"system": "NONE", "scale_length": 1.0, "length_unit": "ADAPTIVE", "system_rotation": "DEGREES"},
        }
        r["mhr"]["armature_object_transform"] = {
            "matrix_world": I, "matrix_basis": I, "location": [0.0, 0.0, 0.0],
            "rotation_euler": [0.0, 0.0, 0.0], "scale": [1.0, 1.0, 1.0],
        }
        validator.validate_scene_report(r)
        del r["mhr"]["joints"]["joint_125"]
        with self.assertRaises(validator.ValidationError):
            validator.validate_scene_report(r)

    def test_schema_v6_requires_surface_diagnostics_for_all_126_joints(self):
        source = (ROOT / "tools" / "build_skull_mhr_calibration_scene.py").read_text(encoding="utf-8")
        self.assertIn('for name in sorted(rig.data.bones.keys()):', source)
        self.assertIn('"candidate_joint_diagnostics": candidate_joint_diagnostics', source)
        validator_source = (ROOT / "tools" / "validate_skull_mhr_calibration_report.py").read_text(encoding="utf-8")
        self.assertIn('len(candidate_joints) == EXPECTED_JOINTS', validator_source)
        self.assertIn('set(candidate_joints) == set(joints)', validator_source)

    def test_builder_does_not_attach_before_landmarks_are_reviewed(self):
        source = (ROOT / "tools" / "build_skull_mhr_calibration_scene.py").read_text(encoding="utf-8")
        self.assertIn("MEASUREMENT_SCENE_BUILT_NO_ATTACHMENT", source)
        self.assertIn('"attachment_created": False', source)
        self.assertIn("Measurement-only preflight", source)
        self.assertNotIn("MHR126_RigidAttachment", source)
        self.assertNotIn("attachment_bindings =", source)
        self.assertNotIn('group.add(vertex_indices, 1.0, "REPLACE")', source)
        self.assertNotIn("anatomy_obj.modifiers.new", source)

    def test_uncalibrated_rigid_attachment_report_is_rejected(self):
        report = scene()
        report["schema_version"] = 3
        report["status"] = "RIGID_ATTACHMENT_CREATED_PENDING_POSE_VALIDATION"
        report["attachment"].update({"rigid_armature_bindings_created": True,
            "binding_mode": "single_joint_vertex_group_and_armature_modifier",
            "mhr_rig_modified": False, "mhr_body_weights_modified": False})
        report["validation"]["rigid_attachment_binding"] = "PASS"
        with self.assertRaises(validator.ValidationError):
            validator.validate_scene_report(report)

    def test_valid_preflight_report(self):
        self.assertTrue(validator.validate_scene_report(scene()))

    def test_surface_proximity_diagnostics_are_checked_without_calibrating(self):
        r=scene()
        r["visual_previews"]={"attachment_created":False,"attachment_mode":"none_measurement_only",
          "attachment_targets_intent":{"skull":"c_head","mandible":"c_jaw"},"jaw_pivot_validation":"REVIEW_REQUIRED_MISMATCH",
          "jaw_pivot_surface_distance_m":0.085,"alignment_diagnostics":{
          "method":"joint_head_to_world_AABB_and_evaluated_mesh_nearest_surface_proximity_only_not_anatomical_calibration",
          "c_head_to_cranium_surface":{"distance_m":0.003,"nearest_surface_point_world":[0.0,0.1,0.2],"face_index":12},
          "c_jaw_to_mandible_surface":{"distance_m":0.085,"nearest_surface_point_world":[0.1,0.2,0.3],"face_index":1288}},
          "alignment_warnings":["c_jaw_to_mandible_surface_distance_m"]}
        self.assertTrue(validator.validate_scene_report(r))
        r["visual_previews"]["alignment_diagnostics"]["c_jaw_to_mandible_surface"]["distance_m"]=-0.1
        with self.assertRaises(validator.ValidationError): validator.validate_scene_report(r)

    def test_candidate_joint_diagnostics_are_proximity_only(self):
        r=scene()
        r["visual_previews"]={"attachment_created":False,"attachment_mode":"none_measurement_only",
          "attachment_targets_intent":{"skull":"c_head","mandible":"c_jaw"},"jaw_pivot_validation":"REVIEW_REQUIRED_MISMATCH",
          "jaw_pivot_surface_distance_m":0.1,"alignment_diagnostics":{
          "method":"joint_head_to_world_AABB_and_evaluated_mesh_nearest_surface_proximity_only_not_anatomical_calibration",
          "c_head_to_cranium_surface":{"distance_m":0.0,"nearest_surface_point_world":[0,0,0],"face_index":0},
          "c_jaw_to_mandible_surface":{"distance_m":0.1,"nearest_surface_point_world":[0,0,0],"face_index":1}},
          "candidate_joint_method":"native_joint_head_to_evaluated_surface_proximity_only_no_anatomical_mapping",
          "candidate_joint_diagnostics":{"c_jaw_null":{"head_world":[0,0,0],"tail_world":[0,0,1],
            "to_cranium_surface":{"distance_m":0.2,"nearest_surface_point_world":[0,0,0],"face_index":0},
            "to_mandible_surface":{"distance_m":0.01,"nearest_surface_point_world":[0,0,0],"face_index":1}}}}
        self.assertTrue(validator.validate_scene_report(r))
        r["visual_previews"]["jaw_pivot_validation"]="PENDING_REVIEW"
        with self.assertRaises(validator.ValidationError): validator.validate_scene_report(r)
        r["visual_previews"]["jaw_pivot_validation"]="REVIEW_REQUIRED_MISMATCH"
        r["visual_previews"]["candidate_joint_method"]="approved_attachment"
        with self.assertRaises(validator.ValidationError): validator.validate_scene_report(r)

    def test_surface_diagnostic_cannot_claim_anatomical_calibration(self):
        r=scene()
        r["visual_previews"]={"attachment_created":False,"attachment_mode":"none_measurement_only",
          "attachment_targets_intent":{"skull":"c_head","mandible":"c_jaw"},"jaw_pivot_validation":"PENDING_REVIEW",
          "jaw_pivot_surface_distance_m":0.0,"alignment_diagnostics":{
          "method":"anatomical_calibration",
          "c_head_to_cranium_surface":{"distance_m":0.0,"nearest_surface_point_world":[0,0,0],"face_index":0},
          "c_jaw_to_mandible_surface":{"distance_m":0.0,"nearest_surface_point_world":[0,0,0],"face_index":0}}}
        with self.assertRaises(validator.ValidationError): validator.validate_scene_report(r)

    def test_66_bone_rig_rejected(self):
        r=scene(); r["mhr"]["joint_count"]=66
        with self.assertRaises(validator.ValidationError): validator.validate_scene_report(r)

    def test_fabricated_attachment_matrix_rejected(self):
        c=config(); c["meshes"]["cranium"]["local_matrix"]=I
        with self.assertRaises(validator.ValidationError): validator.validate_attachment_config(c)

    def test_welding_rejected(self):
        r=scene(); r["attachment"]["meshes_welded"]=True
        with self.assertRaises(validator.ValidationError): validator.validate_scene_report(r)

    def test_schema_v2_requires_all_three_signatures(self):
        r=scene(); r["schema_version"]=2; r["mhr"].pop("required_joints")
        r["mhr"]["joints"]={"c_head":{"rest_world_matrix":I},"c_jaw":{"rest_world_matrix":I}}
        for k in ("joint_signature_sha256","skin_weight_signature_sha256","mesh_geometry_signature_sha256"): r["mhr"][k]="a"*64
        r["validation"].update({"mhr_joint_signature_stable_during_import":"PASS",
          "mhr_skin_weights_stable_during_import":"PASS","mhr_mesh_geometry_stable_during_import":"PASS"})
        validator.validate_scene_report(r)
        r["mhr"].pop("skin_weight_signature_sha256")
        with self.assertRaises(validator.ValidationError): validator.validate_scene_report(r)

    def test_non_numeric_matrix_rejected(self):
        with self.assertRaises(validator.ValidationError): validator.matrix([["x",0,0,0],[0,1,0,0],[0,0,1,0],[0,0,0,1]],"test")

    def test_singular_matrix_rejected(self):
        with self.assertRaises(validator.ValidationError): validator.matrix([[1,0,0,0],[2,0,0,0],[0,0,1,0],[0,0,0,1]],"test")

    def test_bounds_consistency_enforced(self):
        r=scene(); r["skull_reference"]["meshes"][0]["bounds_world"]["dimensions"][0]=3.
        with self.assertRaises(validator.ValidationError): validator.validate_scene_report(r)

    def test_import_report_warns_on_topology_and_roundtrip_counts(self):
        warnings=validator.validate_import_report(import_report())
        self.assertTrue(any("topology review warnings" in w for w in warnings))
        self.assertTrue(any("vertex count differs" in w for w in warnings))

    def test_missing_mandible_rejected(self):
        r=import_report(); r["export_validation"]["fbx"]["meshes"].pop()
        with self.assertRaises(validator.ValidationError): validator.validate_import_report(r)

    def test_glb_fbx_mesh_identity_mismatch_rejected(self):
        r=import_report(); r["export_validation"]["fbx"]["meshes"][1]["name"]="teeth"
        with self.assertRaises(validator.ValidationError): validator.validate_import_report(r)


    def test_fbx_global_settings_audit_rejects_missing_authored_values(self):
        source = (ROOT / "tools" / "build_skull_mhr_calibration_scene.py").read_text(encoding="utf-8")
        self.assertIn("value = getter(properties, property_name, None)", source)
        self.assertIn("Source FBX GlobalSettings is missing required property", source)
        self.assertNotIn('number(properties, b"UnitScaleFactor", 1.0)', source)
        self.assertNotIn('integer(properties, b"FrontAxis", 1)', source)


    def test_transform_diagnostics_separate_aabb_center_from_surface_and_do_not_infer_axes(self):
        source = (ROOT / "tools" / "build_skull_mhr_calibration_scene.py").read_text(encoding="utf-8")
        self.assertIn("def object_transform_diagnostics(", source)
        self.assertIn('"joint_head_to_world_aabb_center_distance_m"', source)
        self.assertIn('"scale_baked_into_vertices": "NOT_INFERABLE_FROM_OBJECT_SCALE_ALONE"', source)
        self.assertIn('"axis_interpretation": "WORLD_AABB_AXIS_ONLY_NOT_ANATOMICAL_ORIENTATION"', source)
        self.assertIn('"c_jaw_to_mandible_bounds_center_distance_m"', source)
        self.assertIn('"c_jaw_to_mandible_surface": jaw_surface', source)
        self.assertIn('"center_distance_is_not_surface_distance": True', source)
        self.assertIn('"status": "BLOCKED_NO_REVIEWED_LANDMARKS"', source)
        self.assertIn('"transform_applied": False', source)
        validator_source = (ROOT / "tools" / "validate_skull_mhr_calibration_report.py").read_text(encoding="utf-8")
        self.assertIn("if schema >= 7:", validator_source)
        self.assertIn("AABB-center and nearest-surface measurements must remain distinct", validator_source)

    def test_raw_fbx_model_audit_records_jaw_head_trs_and_parent_chain(self):
        source = (ROOT / "tools" / "build_skull_mhr_calibration_scene.py").read_text(encoding="utf-8")
        self.assertIn("def fbx_source_model_node_audit(", source)
        self.assertIn('b"Lcl Translation"', source)
        self.assertIn('b"Lcl Rotation"', source)
        self.assertIn('b"Lcl Scaling"', source)
        self.assertIn('b"PreRotation"', source)
        self.assertIn('b"PostRotation"', source)
        self.assertIn('b"RotationOrder"', source)
        self.assertIn('fbx_importer.elem_find_iter(connections, b"C")', source)
        self.assertIn("if child_id in models and parent_id in models:", source)
        self.assertIn("non_model_oo_parents_by_child", source)
        self.assertIn('"parent_chain_root_to_parent"', source)
        self.assertIn("source_fbx_model_audit = fbx_source_model_node_audit", source)
        self.assertIn('"source_model_node_audit": source_fbx_model_audit', source)

if __name__ == "__main__":
    unittest.main()
