#!/usr/bin/env python3
"""Build a guarded, separate anatomical armature without touching canonical MHR."""
from __future__ import annotations
import argparse, json, math, sys
from pathlib import Path
import bpy
from mathutils import Quaternion, Vector

EXPECTED_MHR_BONES = 126
REQUIRED_STRUCTURES = {"scapula", "radius", "ulna", "fibula"}
REQUIRED_SIDES = {"left", "right"}

def finite_vector(value, length, label):
    if not isinstance(value, list) or len(value) != length:
        raise ValueError(f"{label}: expected {length} numeric values")
    result = [float(v) for v in value]
    if not all(math.isfinite(v) for v in result):
        raise ValueError(f"{label}: non-finite value")
    return result

def validate_layer(layer):
    if layer.get("schema_version") != 1:
        raise ValueError("Unsupported auxiliary anatomy schema")
    canonical = layer.get("canonical_rig", {})
    if canonical.get("bone_count") != EXPECTED_MHR_BONES or canonical.get("immutable") is not True:
        raise ValueError("Canonical MHR-126 immutable contract is missing")
    if any(canonical.get(k) is not False for k in ("source_bones_modified","skin_weights_modified","bind_pose_modified")):
        raise ValueError("Canonical MHR mutation flags must remain false")
    if layer.get("units") != "metres":
        raise ValueError("Auxiliary anatomy coordinates must use metric metres")
    frame_missing = layer.get("coordinate_frame_status") != "VERIFIED"
    records = layer.get("bones")
    if not isinstance(records, list) or len(records) != 8:
        raise ValueError("Exactly eight bilateral auxiliary records are required")
    ids = [row.get("id") for row in records]
    if len(set(ids)) != 8 or any(not isinstance(x, str) or not x for x in ids):
        raise ValueError("Auxiliary bone IDs must be unique non-empty strings")
    if {row.get("anatomical_structure") for row in records} != REQUIRED_STRUCTURES:
        raise ValueError("Required anatomical structures are incomplete")
    missing = ["coordinate_frame_status"] if frame_missing else []
    for structure in REQUIRED_STRUCTURES:
        pair = [r for r in records if r.get("anatomical_structure") == structure]
        if len(pair) != 2 or {r.get("side") for r in pair} != REQUIRED_SIDES:
            raise ValueError(f"{structure}: exactly one left and one right record required")
    for row in records:
        label = row["id"]
        if row.get("deformation_enabled") is not False:
            raise ValueError(f"{label}: deformation must remain disabled")
        if row.get("review_status") != "VERIFIED":
            missing.append(f"{label}.review_status")
        ref = row.get("source_reference")
        if not isinstance(ref, dict) or not all(isinstance(ref.get(k), str) and ref[k].strip() for k in ("uri","license","evidence")):
            missing.append(f"{label}.source_reference(uri/license/evidence)")
        for field in ("joint_center_local_m","head_local_m","tail_local_m"):
            value = row.get(field)
            if value is None:
                missing.append(f"{label}.{field}")
            else:
                finite_vector(value, 3, f"{label}.{field}")
        q = row.get("orientation_local")
        if q is None:
            missing.append(f"{label}.orientation_local")
        else:
            qv = finite_vector(q, 4, f"{label}.orientation_local")
            norm = math.sqrt(sum(v*v for v in qv))
            if abs(norm - 1.0) > 1e-3:
                raise ValueError(f"{label}: orientation quaternion must be normalized (w,x,y,z)")
        if row.get("mhr_anchor_candidates") is None:
            raise ValueError(f"{label}: MHR anchor candidates must be explicitly declared")
        if row.get("head_local_m") is not None and row.get("tail_local_m") is not None:
            h = finite_vector(row["head_local_m"], 3, label+".head")
            t = finite_vector(row["tail_local_m"], 3, label+".tail")
            if math.dist(h,t) <= 1e-5:
                raise ValueError(f"{label}: zero or implausibly short bone segment")
    return missing

def snapshot_source(armature):
    meshes = {}
    for obj in bpy.context.scene.objects:
        if obj.type != "MESH" or not any(m.type == "ARMATURE" and m.object == armature for m in obj.modifiers):
            continue
        meshes[obj.name] = {
            "vertices": len(obj.data.vertices), "polygons": len(obj.data.polygons),
            "groups": [g.name for g in obj.vertex_groups],
            "weights": [[int(a.group), round(float(a.weight), 8)] for v in obj.data.vertices for a in v.groups],
            "matrix_world": [round(float(x), 9) for row in obj.matrix_world for x in row],
        }
    return {
        "bone_names":[b.name for b in armature.data.bones],
        "bone_count":len(armature.data.bones),
        "parents":{b.name:(b.parent.name if b.parent else None) for b in armature.data.bones},
        "matrix_world":[round(float(x),9) for row in armature.matrix_world for x in row],
        "meshes":meshes,
    }

def main():
    argv = sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else sys.argv[1:]
    parser=argparse.ArgumentParser()
    parser.add_argument("--fbx",type=Path,required=True)
    parser.add_argument("--catalog",type=Path,required=True)
    parser.add_argument("--out",type=Path,required=True)
    parser.add_argument("--report",type=Path,required=True)
    parser.add_argument("--validate-only",action="store_true")
    args=parser.parse_args(argv)
    args.out.parent.mkdir(parents=True,exist_ok=True); args.report.parent.mkdir(parents=True,exist_ok=True)
    layer=json.loads(args.catalog.read_text(encoding="utf-8"))
    missing=validate_layer(layer)
    report={"schema_version":1,"status":"BLOCKED_UNCALIBRATED" if missing else "CALIBRATED_INPUT_ACCEPTED",
      "canonical_mhr_expected_bones":126,"auxiliary_records":len(layer["bones"]),
      "missing_calibration_fields":missing,"generated_auxiliary_bones":0,
      "source_fbx_modified":False,"canonical_rig_modified":False,"skin_weights_modified":False,
      "bind_pose_modified":False,"deformation_enabled":False,
      "coordinate_frame":layer.get("coordinate_frame"),"coordinate_frame_status":layer.get("coordinate_frame_status")}
    if missing:
        report["reason"]="No auxiliary geometry is created until every record has verified coordinates, orientation, joint centre and provenance."
        args.report.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
        if args.validate_only:
            print(json.dumps(report)); return 0
        raise SystemExit("BLOCKED: anatomical auxiliary inputs are not independently calibrated")
    if args.validate_only:
        report["reason"]="Inputs validated; validate-only mode never creates geometry."
        args.report.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
        print(json.dumps(report)); return 0
    if not args.fbx.is_file(): raise FileNotFoundError(args.fbx)
    objects_before=set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(args.fbx.resolve()),use_anim=False)
    imported=set(bpy.data.objects)-objects_before
    armatures=[o for o in imported if o.type=="ARMATURE"]
    if len(armatures)!=1 or len(armatures[0].data.bones)!=EXPECTED_MHR_BONES:
        raise RuntimeError("FBX must add exactly one new canonical MHR-126 armature")
    source=armatures[0]; before=snapshot_source(source)
    data=bpy.data.armatures.new("AutoMindAI_Anatomical_Auxiliary_Data")
    obj=bpy.data.objects.new("AutoMindAI_Anatomical_Auxiliary_Rig",data)
    bpy.context.scene.collection.objects.link(obj)
    obj.matrix_world=source.matrix_world.copy()
    bpy.context.view_layer.objects.active=obj; obj.select_set(True); source.select_set(False)
    bpy.ops.object.mode_set(mode="EDIT")
    for row in layer["bones"]:
        head=Vector(finite_vector(row["head_local_m"],3,row["id"]+".head"))
        tail=Vector(finite_vector(row["tail_local_m"],3,row["id"]+".tail"))
        quat=Quaternion(finite_vector(row["orientation_local"],4,row["id"]+".orientation"))
        bone=data.edit_bones.new(row["id"]); bone.head=head; bone.tail=tail
        # Blender align_roll aligns the bone's local Z axis to the supplied vector.
        desired_z=quat @ Vector((0.0,0.0,1.0))
        axis=(tail-head).normalized()
        roll_axis=desired_z-axis*desired_z.dot(axis)
        if roll_axis.length<=1e-6: raise ValueError(row["id"]+": orientation is parallel to bone axis")
        bone.align_roll(roll_axis)
    bpy.ops.object.mode_set(mode="OBJECT")
    for bone in data.bones: bone.use_deform=False
    after=snapshot_source(source)
    if before!=after: raise RuntimeError("Canonical MHR source armature, transforms or skin weights changed")
    report.update({"status":"BUILT_SEPARATE_NONDEFORMING_ARMATURE","generated_auxiliary_bones":len(data.bones),
      "auxiliary_armature":obj.name,"source_mhr_bone_count_before":before["bone_count"],
      "source_mhr_bone_count_after":after["bone_count"],"source_mhr_unchanged":True})
    bpy.ops.wm.save_as_mainfile(filepath=str(args.out.resolve()))
    args.report.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    print(json.dumps(report))

if __name__=="__main__": main()
