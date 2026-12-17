"""Validate MHR-126 skull preflight reports without requiring Blender."""
import argparse, json, math
from pathlib import Path

EXPECTED_JOINTS = 126
REQUIRED_JOINTS = {"c_head", "c_jaw"}

class ValidationError(ValueError):
    pass

def require(ok, message):
    if not ok: raise ValidationError(message)

def numeric(values, size, label):
    require(isinstance(values, list) and len(values) == size, f"{label}: expected {size} numbers")
    require(all(isinstance(x, (int, float)) and not isinstance(x, bool) and math.isfinite(float(x)) for x in values),
            f"{label}: non-numeric or non-finite value")

def matrix(value, label):
    require(isinstance(value, list) and len(value) == 4, f"{label}: expected 4x4 matrix")
    for i, row in enumerate(value): numeric(row, 4, f"{label}[{i}]")
    require(all(abs(float(value[3][i])) <= 1e-9 for i in range(3)) and abs(float(value[3][3])-1) <= 1e-9,
            f"{label}: invalid homogeneous row")
    a,b,c = ([float(x) for x in row[:3]] for row in value[:3])
    det = a[0]*(b[1]*c[2]-b[2]*c[1])-a[1]*(b[0]*c[2]-b[2]*c[0])+a[2]*(b[0]*c[1]-b[1]*c[0])
    require(abs(det) > 1e-12, f"{label}: singular basis")

def validate_scene_report(report):
    warnings=[]
    require(report.get("schema_version",1) in (1,2,3,4,5,6,7), "Unsupported scene report schema")
    schema = report.get("schema_version",1)
    require(report.get("status") == "MEASUREMENT_SCENE_BUILT_NO_ATTACHMENT",
            "Scene must remain measurement-only until anatomical landmarks are approved")
    mhr=report.get("mhr") or {}
    require(mhr.get("joint_count")==EXPECTED_JOINTS, "MHR must contain exactly 126 joints")
    if report.get("schema_version",1)>=2:
        for key in ("joint_signature_sha256","skin_weight_signature_sha256","mesh_geometry_signature_sha256"):
            value=mhr.get(key)
            require(isinstance(value,str) and len(value)==64 and all(c in "0123456789abcdef" for c in value.lower()), f"Missing/invalid {key}")
        gates=report.get('validation') or {}
        for key in ("mhr_joint_signature_stable_during_import","mhr_skin_weights_stable_during_import","mhr_mesh_geometry_stable_during_import"):
            require(gates.get(key)=="PASS", f"MHR integrity gate failed: {key}")
    joints=mhr.get("joints",mhr.get("required_joints",{}))
    require(REQUIRED_JOINTS.issubset(joints), "Missing c_head or c_jaw joint record")
    for name in REQUIRED_JOINTS: matrix(joints[name].get("rest_world_matrix"), f"joint.{name}")
    if schema >= 5:
        require(isinstance(joints, dict) and len(joints) == EXPECTED_JOINTS,
                "Schema 5 requires the complete 126-joint MHR inventory")
        require(all(isinstance(name, str) and name for name in joints),
                "MHR joint inventory contains an invalid name")
        for name, joint in joints.items():
            require(isinstance(joint, dict), f"Invalid joint record: {name}")
            require(joint.get("parent") is None or joint.get("parent") in joints,
                    f"Missing parent joint in inventory: {name}")
            require(isinstance(joint.get("use_deform"), bool),
                    f"Missing deform flag: {name}")
            length = joint.get("length_armature_local")
            require(isinstance(length, (int, float)) and not isinstance(length, bool)
                    and math.isfinite(float(length)) and length >= 0,
                    f"Invalid local bone length: {name}")
            matrix(joint.get("rest_world_matrix"), f"joint.{name}")
            for field in ("head_armature_local", "tail_armature_local", "head_world", "tail_world"):
                numeric(joint.get(field), 3, f"joint.{name}.{field}")
    if schema >= 3:
        imported = mhr.get("fbx_import") or {}
        if schema == 3:
            require(imported.get("operator") == "bpy.ops.import_scene.fbx"
                    and imported.get("use_anim") is False
                    and imported.get("automatic_bone_orientation") is False,
                    "MHR FBX import settings must explicitly preserve source bone orientation")
        else:
            expected_settings = {
                "use_manual_orientation": False, "axis_forward": "-Z", "axis_up": "Y",
                "global_scale": 1.0, "bake_space_transform": False, "use_anim": False,
                "ignore_leaf_bones": False, "force_connect_children": False,
                "automatic_bone_orientation": False, "primary_bone_axis": "Y",
                "secondary_bone_axis": "X", "use_prepost_rot": True,
            }
            require(imported.get("operator") == "bpy.ops.import_scene.fbx"
                    and imported.get("settings") == expected_settings,
                    "FBX coordinate/rest-pose import settings differ from the pinned contract")
            require(imported.get("axis_source") == "embedded_fbx_global_settings"
                    and imported.get("manual_axis_override_applied") is False
                    and isinstance(imported.get("embedded_axis_unit_metadata"), dict),
                    "FBX embedded axis/unit metadata provenance is missing or overstated")
            embedded = imported["embedded_axis_unit_metadata"]
            for key in ("unit_scale_factor", "original_unit_scale_factor"):
                value = embedded.get(key)
                require(isinstance(value, (int, float)) and not isinstance(value, bool)
                        and math.isfinite(float(value)) and value > 0,
                        f"Invalid embedded FBX unit scale: {key}")
            require(isinstance(embedded.get("fbx_version"), int) and embedded["fbx_version"] >= 7100,
                    "Unsupported or missing source FBX version")
            for axis in ("front_axis", "up_axis", "coord_axis"):
                require(isinstance(embedded.get(axis), int) and embedded[axis] in (0, 1, 2),
                        f"Invalid embedded FBX axis index: {axis}")
            for axis_sign in ("front_axis_sign", "up_axis_sign", "coord_axis_sign"):
                require(isinstance(embedded.get(axis_sign), int) and embedded[axis_sign] in (-1, 1),
                        f"Invalid embedded FBX axis sign: {axis_sign}")
            available = imported.get("operator_rna_properties")
            require(isinstance(available, list) and set(expected_settings).issubset(available),
                    "Blender FBX operator RNA does not expose all pinned import properties")
            units = mhr.get("scene_unit_settings") or {}
            for phase in ("before_import", "after_import"):
                item = units.get(phase) or {}
                require(item.get("system") in ("NONE", "METRIC", "IMPERIAL"),
                        f"Invalid Blender scene unit system: {phase}")
                require(isinstance(item.get("scale_length"), (int, float))
                        and math.isfinite(float(item["scale_length"])) and item["scale_length"] > 0,
                        f"Invalid Blender scene scale_length: {phase}")
                require(isinstance(item.get("length_unit"), str)
                        and isinstance(item.get("system_rotation"), str),
                        f"Incomplete Blender scene unit settings: {phase}")
            require(units["before_import"] == units["after_import"],
                    "FBX import changed Blender scene unit settings")
        armature_transform = mhr.get("armature_object_transform") or {}
        matrix(armature_transform.get("matrix_world"), "mhr.armature_object_transform.matrix_world")
        matrix(armature_transform.get("matrix_basis"), "mhr.armature_object_transform.matrix_basis")
        numeric(armature_transform.get("location"), 3, "mhr.armature_object_transform.location")
        numeric(armature_transform.get("rotation_euler"), 3, "mhr.armature_object_transform.rotation_euler")
        numeric(armature_transform.get("scale"), 3, "mhr.armature_object_transform.scale")
        for name in REQUIRED_JOINTS:
            numeric(joints[name].get("head_armature_local"), 3, f"joint.{name}.head_armature_local")
            numeric(joints[name].get("tail_armature_local"), 3, f"joint.{name}.tail_armature_local")
    skull=report.get("skull_reference") or {}
    meshes=skull.get("mesh_objects",skull.get("meshes",[]))
    require(isinstance(meshes,list) and len(meshes)==2, "Expected separate cranium and mandible meshes")
    names={str(x.get("name","")).casefold() for x in meshes}
    require(any(n=="skull" or n.startswith("skull.") for n in names), "Cranium mesh missing")
    require(any(n=="mandible" or n.startswith("mandible.") for n in names), "Mandible mesh missing")
    for item in meshes:
        require(int(item.get("vertices",0))>0 and int(item.get("polygons",item.get("faces",0)))>0, f"Empty mesh: {item.get('name')}")
        bounds=item.get("bounds_world") or {}
        for key in ("min","max","dimensions"): numeric(bounds.get(key),3,f"{item.get('name')}.key")
        for i in range(3):
            lo,hi,dim=(float(bounds[k][i]) for k in ("min","max","dimensions"))
            require(hi>=lo and dim>0 and math.isclose(dim,hi-lo,rel_tol=1e-5,abs_tol=1e-7), f"Invalid bounds: {item.get('name')} axis {i}")
    visual = report.get("visual_previews") or {}
    if visual:
        require(visual.get("attachment_created") is False,
                "Visual preview must not claim an attachment was created")
        require(visual.get("attachment_mode") == "none_measurement_only",
                "Visual preview must report measurement-only mode")
        require(visual.get("attachment_targets_intent") == {"skull": "c_head", "mandible": "c_jaw"},
                "Visual preview attachment target intent is missing or invalid")
    proximity = visual.get("alignment_diagnostics")
    if proximity is not None:
        method = proximity.get("method")
        require(isinstance(method, str) and "nearest_surface_proximity_only_not_anatomical_calibration" in method,
                "Surface proximity diagnostics must not claim anatomical calibration")
        for key in ("c_head_to_cranium_surface", "c_jaw_to_mandible_surface"):
            item = proximity.get(key) or {}
            distance = item.get("distance_m")
            require(isinstance(distance, (int, float)) and not isinstance(distance, bool)
                    and math.isfinite(float(distance)) and distance >= 0,
                    f"Invalid surface proximity distance: {key}")
            numeric(item.get("nearest_surface_point_world"), 3, f"{key}.nearest_surface_point_world")
            face_index = item.get("face_index")
            require(isinstance(face_index, int) and not isinstance(face_index, bool) and face_index >= 0,
                    f"Invalid nearest surface face index: {key}")
        alignment_warnings = visual.get("alignment_warnings", [])
        require(isinstance(alignment_warnings, list) and all(isinstance(x, str) for x in alignment_warnings),
                "Invalid alignment warning list")
    if schema >= 7:
        require(proximity.get("center_distance_is_not_surface_distance") is True,
                "AABB-center and nearest-surface measurements must remain distinct")
        require(proximity.get("axis_and_scale_are_descriptive_not_registration_inputs") is True,
                "Axis/scale diagnostics must not be used as automatic registration inputs")
        for key in ("c_head_to_cranium_bounds_center_distance_m",
                    "c_jaw_to_mandible_bounds_center_distance_m"):
            value = proximity.get(key)
            require(isinstance(value, (int, float)) and not isinstance(value, bool)
                    and math.isfinite(float(value)) and value >= 0,
                    f"Invalid AABB-center distance: {key}")
        for key in ("cranium_object_transform", "mandible_object_transform"):
            item = proximity.get(key) or {}
            matrix(item.get("matrix_world"), f"alignment_diagnostics.{key}.matrix_world")
            matrix(item.get("matrix_basis"), f"alignment_diagnostics.{key}.matrix_basis")
            for field in ("object_scale_local", "object_scale_world",
                          "local_aabb_dimensions", "world_aabb_dimensions", "world_aabb_center"):
                numeric(item.get(field), 3, f"alignment_diagnostics.{key}.{field}")
            center_distance = item.get("joint_head_to_world_aabb_center_distance_m")
            require(isinstance(center_distance, (int, float)) and not isinstance(center_distance, bool)
                    and math.isfinite(float(center_distance)) and center_distance >= 0,
                    f"Invalid object center distance: {key}")
            require(item.get("scale_baked_into_vertices") == "NOT_INFERABLE_FROM_OBJECT_SCALE_ALONE",
                    f"Object scale must not be treated as proof of baked vertex scale: {key}")
            require(item.get("axis_interpretation") == "WORLD_AABB_AXIS_ONLY_NOT_ANATOMICAL_ORIENTATION",
                    f"World AABB axis must not be presented as anatomical orientation: {key}")
        registration = report.get("registration_review") or {}
        require(registration.get("status") == "BLOCKED_NO_REVIEWED_LANDMARKS"
                and registration.get("method") == "paired_rigid_landmark_registration_without_scale"
                and registration.get("minimum_correspondences") == 3
                and registration.get("transform_computed") is False
                and registration.get("transform_applied") is False
                and registration.get("source_geometry_modified") is False,
                "Registration must remain blocked until reviewed landmark correspondences exist")
        require(registration.get("fit_residuals") is None,
                "Uncomputed landmark registration cannot contain fabricated fit residuals")

    jaw_distance = (visual.get("alignment_diagnostics") or {}).get("c_jaw_to_mandible_surface", {}).get("distance_m")
    if jaw_distance is not None:
        require(isinstance(jaw_distance, (int, float)) and not isinstance(jaw_distance, bool)
                and math.isfinite(float(jaw_distance)) and jaw_distance >= 0,
                "Invalid jaw-to-mandible surface distance")
        expected_jaw_status = "REVIEW_REQUIRED_MISMATCH" if jaw_distance > 0.01 else "PENDING_REVIEW"
        require(visual.get("jaw_pivot_validation") == expected_jaw_status,
                "Jaw pivot must remain explicitly blocked when the c_jaw-to-mandible gap exceeds 10 mm")
        require(math.isclose(float(visual.get("jaw_pivot_surface_distance_m", -1)), float(jaw_distance), rel_tol=1e-6, abs_tol=1e-9),
                "Jaw pivot surface distance must match the measured diagnostic")

    candidate_joints = visual.get("candidate_joint_diagnostics", {})
    if schema >= 6:
        require(isinstance(candidate_joints, dict) and len(candidate_joints) == EXPECTED_JOINTS,
                "Schema 6 requires surface proximity diagnostics for all 126 native joints")
        require(set(candidate_joints) == set(joints),
                "Candidate joint diagnostics must cover the exact native MHR joint inventory")
    if candidate_joints:
        require(isinstance(candidate_joints, dict), "Invalid candidate joint diagnostics")
        method = visual.get("candidate_joint_method")
        require(method == "native_joint_head_to_evaluated_surface_proximity_only_no_anatomical_mapping",
                "Candidate joint diagnostics must not claim anatomical mapping")
        for name, item in candidate_joints.items():
            require(isinstance(name, str) and isinstance(item, dict), "Invalid candidate joint entry")
            numeric(item.get("head_world"), 3, f"{name}.head_world")
            numeric(item.get("tail_world"), 3, f"{name}.tail_world")
            for surface_key in ("to_cranium_surface", "to_mandible_surface"):
                surface = item.get(surface_key) or {}
                distance = surface.get("distance_m")
                require(isinstance(distance, (int, float)) and not isinstance(distance, bool)
                        and math.isfinite(float(distance)) and distance >= 0,
                        f"Invalid candidate surface distance: {name}.{surface_key}")
                numeric(surface.get("nearest_surface_point_world"), 3,
                        f"{name}.{surface_key}.nearest_surface_point_world")
                face_index = surface.get("face_index")
                require(isinstance(face_index, int) and not isinstance(face_index, bool) and face_index >= 0,
                        f"Invalid candidate face index: {name}.{surface_key}")

    gates=report.get("validation") or {}
    attach=report.get("attachment") or {}
    require(attach.get("cranium_target")=="c_head" and attach.get("mandible_target")=="c_jaw", "Wrong attachment targets")
    for key in ("transforms_calibrated","objects_parented","weights_transferred","meshes_welded"):
        require(attach.get(key, False) is False, f"Unsafe attachment flag: {key}")
    require(attach.get("rigid_armature_bindings_created", False) is False,
            "Uncalibrated rigid armature bindings are forbidden")
    require(attach.get("binding_mode") in (None, "none"),
            "A measurement-only scene must not contain an attachment binding mode")
    require(attach.get("mhr_rig_modified", False) is False and attach.get("mhr_body_weights_modified", False) is False,
            "Canonical MHR rig/body weights must remain unchanged")
    require(gates.get("rigid_attachment_binding") in (None, "NOT_CREATED_BY_DESIGN"),
            "Rigid attachment must remain uncreated until anatomical landmarks are reviewed")
    require(gates.get("mhr_126_immutable_contract")=="PASS" and gates.get("separate_nonempty_skull_and_mandible")=="PASS", "MHR/separate-mesh contract not passed")
    for key in ("neutral_alignment","jaw_articulation","ue56_runtime","blender_visual_review"):
        if gates.get(key) not in (None,"PASS"): warnings.append(f"{key} remains {gates[key]}")
    return warnings

def validate_attachment_config(config):
    require(config.get("schema_version")==1, "Unsupported attachment config schema")
    rig=config.get("target_rig") or {}
    require(rig.get("joint_count")==126 and rig.get("immutable") is True, "Config must target immutable MHR-126")
    meshes=config.get("meshes") or {}
    for role,joint in (("cranium","c_head"),("mandible","c_jaw")):
        item=meshes.get(role) or {}
        require(item.get("attachment_joint")==joint, f"Invalid {role} target")
        require(item.get("local_matrix") is None and item.get("matrix_source") is None, f"Unverified {role} transform present")
        require(item.get("transform_status") == "pending", f"{role} transform must remain pending until landmark calibration")
    require(config.get("status") == "pending_calibration", "Integration must remain pending until landmark calibration")
    cal=config.get("calibration") or {}
    require(cal.get("status") in ("pending", "pending_pose_validation") and not cal.get("landmarks"),
            "Calibration cannot be marked complete without reviewed landmarks")
    art=config.get("articulation") or {}
    require(art.get("skull_and_mandible_welded") is False and art.get("skin_weights_transferred") is False, "Meshes/weights must remain separate")

def validate_import_report(report):
    warnings=[]
    require(bool(report.get("source_commit")) and report.get("license")=="CC BY 4.0" and report.get("attribution_required") is True, "Missing pinned source/license attribution")
    policy=report.get("integration_policy") or {}
    require(policy.get("mhr_126_bone_rig_modified") is False and policy.get("skin_weights_modified") is False, "Source MHR rig/weights modified")
    exports=report.get("export_validation") or {}; indexed={}
    for fmt in ("glb","fbx"):
        entry=exports.get(fmt) or {}; meshes=entry.get("meshes")
        require(entry.get("mesh_count")==2 and isinstance(meshes,list) and len(meshes)==2, f"{fmt.upper()} must contain two mesh records")
        indexed[fmt]={str(m.get("name","")).casefold():m for m in meshes}
        names=set(indexed[fmt])
        require(any(n=="skull" or n.startswith("skull.") for n in names) and any(n=="mandible" or n.startswith("mandible.") for n in names), f"{fmt.upper()} lost skull/mandible identity")
        for m in meshes:
            require(int(m.get("vertices",0))>0 and int(m.get("faces",0))>0 and m.get("status") in ("PASS","REVIEW_REQUIRED"), f"Invalid {fmt.upper()} mesh record")
            if m["status"]=="REVIEW_REQUIRED": warnings.append(f"{fmt.upper()} {m['name']} has topology review warnings")
    require(set(indexed["glb"])==set(indexed["fbx"]), "GLB/FBX mesh identities differ")
    for name in indexed["glb"]:
        g,f=indexed["glb"][name],indexed["fbx"][name]
        if g.get("vertices")!=f.get("vertices"): warnings.append(f"{name}: vertex count differs after GLB/FBX round-trip ({g.get('vertices')} vs {f.get('vertices')})")
        if g.get("faces")!=f.get("faces"): warnings.append(f"{name}: polygon count differs after GLB/FBX round-trip")
    if report.get("status")!="PASS_EXTRACTION": warnings.append(f"Extraction status is {report.get('status')}")
    return warnings

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--scene-report",type=Path,required=True); p.add_argument("--attachment-config",type=Path,required=True); p.add_argument("--import-report",type=Path)
    a=p.parse_args(); scene=json.loads(a.scene_report.read_text(encoding="utf-8")); config=json.loads(a.attachment_config.read_text(encoding="utf-8"))
    warnings=validate_scene_report(scene); validate_attachment_config(config)
    if a.import_report: warnings.extend(validate_import_report(json.loads(a.import_report.read_text(encoding="utf-8"))))
    print(json.dumps({"status":"STRUCTURAL_VALIDATION_PASS","warnings":warnings},ensure_ascii=False,indent=2))

if __name__=="__main__":
    try: raise SystemExit(main())
    except (OSError,json.JSONDecodeError,ValidationError,AttributeError,KeyError,TypeError,ValueError) as e: raise SystemExit(f"VALIDATION_FAILED: {e}")
