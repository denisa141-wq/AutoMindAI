#!/usr/bin/env python3
"""Bone-parent the exact audited skull pair to immutable MHR-126 bones."""
from __future__ import annotations
import argparse, hashlib, json, math, sys
from pathlib import Path
import bpy

BONES=126
CRANIUM="VH_SKULL_CRANIAL_MAXILLA_SOURCE"
MANDIBLE="VH_SKULL_MANDIBLE_SOURCE"

def mat_rows(m):
    return [[float(m[r][c]) for c in range(4)] for r in range(4)]

def delta(a,b):
    return max(abs(float(a[r][c]-b[r][c])) for r in range(4) for c in range(4))

def sha(s):
    return hashlib.sha256(s.encode()).hexdigest()

def bone_state(rig):
    rows=[]
    for b in sorted(rig.data.bones,key=lambda x:x.name):
        rows.append({"name":b.name,"parent":b.parent.name if b.parent else None,
                     "matrix":mat_rows(b.matrix_local),"head":list(b.head_local),
                     "tail":list(b.tail_local),"deform":bool(b.use_deform)})
    return sha(json.dumps(rows,sort_keys=True,separators=(",",":"))),rows

def mesh_state(objects):
    rows=[]
    for o in sorted(objects,key=lambda x:x.name):
        groups={g.index:g.name for g in o.vertex_groups}
        rows.append({"name":o.name,"verts":[[float(c).hex() for c in v.co] for v in o.data.vertices],
          "faces":[list(p.vertices) for p in o.data.polygons],"groups":sorted(groups.values()),
          "weights":[[(groups.get(w.group,"INVALID"),float(w.weight).hex())
                      for w in sorted(v.groups,key=lambda x:x.group)] for v in o.data.vertices]})
    return sha(json.dumps(rows,sort_keys=True,separators=(",",":")))

def bone_parent(obj,rig,bone):
    before=obj.matrix_world.copy()
    obj.parent=rig; obj.parent_type="BONE"; obj.parent_bone=bone
    obj.matrix_world=before
    bpy.context.view_layer.update()
    d=delta(before,obj.matrix_world)
    if not math.isfinite(d) or d>1e-6:
        raise RuntimeError(f"{obj.name}: world transform changed during parenting: {d}")
    return d

def main():
    argv=sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else []
    p=argparse.ArgumentParser()
    p.add_argument("--scene",type=Path,required=True)
    p.add_argument("--output-blend",type=Path,required=True)
    p.add_argument("--report",type=Path,required=True)
    a=p.parse_args(argv)
    if not a.scene.is_file() or a.output_blend.resolve()==a.scene.resolve():
        raise RuntimeError("Missing input scene or output would overwrite source scene")
    bpy.ops.wm.open_mainfile(filepath=str(a.scene.resolve()))
    rigs=[o for o in bpy.context.scene.objects if o.type=="ARMATURE" and len(o.data.bones)==BONES]
    if len(rigs)!=1: raise RuntimeError(f"Expected one MHR-126 armature, found {len(rigs)}")
    rig=rigs[0]
    head=rig.data.bones.get("c_head"); jaw=rig.data.bones.get("c_jaw")
    if not head or not jaw or jaw.parent!=head:
        raise RuntimeError("MHR c_head/c_jaw hierarchy contract failed")
    skull=bpy.data.objects.get(CRANIUM); mand=bpy.data.objects.get(MANDIBLE)
    if not skull or not mand or skull.type!="MESH" or mand.type!="MESH" or skull.data==mand.data:
        raise RuntimeError("Separate staged cranium and mandible meshes are required")
    bpy.context.view_layer.update()
    source_sig=mesh_state([skull,mand])
    body=[o for o in bpy.context.scene.objects if o.type=="MESH" and o not in (skull,mand)]
    body_sig=mesh_state(body)
    bones_sig,bones_rows=bone_state(rig)
    source_world={"cranium":skull.matrix_world.copy(),"mandible":mand.matrix_world.copy()}
    skull_delta=bone_parent(skull,rig,"c_head")
    mand_delta=bone_parent(mand,rig,"c_jaw")
    if mesh_state([skull,mand])!=source_sig: raise RuntimeError("Source skull geometry/faces/groups changed")
    if mesh_state(body)!=body_sig: raise RuntimeError("MHR body geometry/weights changed")
    after_sig,after_rows=bone_state(rig)
    if bones_sig!=after_sig or bones_rows!=after_rows: raise RuntimeError("MHR rest skeleton changed")
    bpy.context.view_layer.update()
    skull_neutral=skull.matrix_world.copy(); mand_neutral=mand.matrix_world.copy()
    pose=rig.pose.bones["c_jaw"]; basis=pose.matrix_basis.copy(); mode=pose.rotation_mode
    pose.rotation_mode="XYZ"; pose.rotation_euler=(0.12,0.0,0.0)
    bpy.context.view_layer.update()
    mand_move=delta(mand_neutral,mand.matrix_world)
    skull_move=delta(skull_neutral,skull.matrix_world)
    pose.matrix_basis=basis; pose.rotation_mode=mode
    bpy.context.view_layer.update()
    if mand_move<=1e-5 or skull_move>1e-6:
        raise RuntimeError(f"c_jaw pose response invalid: mandible={mand_move}, cranium={skull_move}")
    if delta(source_world["cranium"],skull.matrix_world)>1e-6 or delta(source_world["mandible"],mand.matrix_world)>1e-6:
        raise RuntimeError("Neutral source transforms were not restored")
    report={
      "schema":"automindai.real_skull_mhr126_bone_attachment","schema_version":1,
      "status":"PROVISIONAL_BONE_ATTACHMENT_CREATED_PENDING_ANATOMICAL_CALIBRATION",
      "blender_version":bpy.app.version_string,"input_scene":a.scene.name,
      "mhr":{"armature":rig.name,"joint_count":len(rig.data.bones),
             "bone_signature_before":bones_sig,"bone_signature_after":after_sig,
             "c_jaw_parent":jaw.parent.name},
      "attachments":{
        "cranium":{"object":skull.name,"parent_type":skull.parent_type,"parent_bone":skull.parent_bone,
                   "world_transform_preserved":skull_delta<=1e-6,"world_matrix":mat_rows(skull.matrix_world)},
        "mandible":{"object":mand.name,"parent_type":mand.parent_type,"parent_bone":mand.parent_bone,
                    "world_transform_preserved":mand_delta<=1e-6,"world_matrix":mat_rows(mand.matrix_world)}},
      "runtime_pose_test":{"status":"PASS_BONE_PARENT_FOLLOW","c_jaw_test_rotation_radians":0.12,
                           "mandible_world_matrix_max_delta":mand_move,"cranium_world_matrix_max_delta":skull_move,
                           "neutral_pose_restored":True},
      "preservation":{"source_mesh_signature_before":source_sig,"source_mesh_signature_after":mesh_state([skull,mand]),
                      "mhr_body_signature_before":body_sig,"mhr_body_signature_after":mesh_state(body),
                      "source_geometry_unchanged":True,"mhr_body_geometry_and_weights_unchanged":True,
                      "mhr_bone_hierarchy_and_rest_matrices_unchanged":True,"meshes_separate":skull.data!=mand.data,
                      "meshes_welded":False,"skin_weights_transferred":False,"source_transforms_recalibrated":False},
      "anatomical_calibration":{"status":"PENDING","units_axes_handedness_origin":"UNKNOWN",
        "neutral_occlusion":"NOT_VALIDATED","bilateral_condyle_fossa_landmarks":"NOT_VALIDATED",
        "physiological_hinge_axis":"NOT_VALIDATED","disc_sliding_and_cartilage_fit":"NOT_VALIDATED"},
      "validation":{"mhr_126_contract":"PASS","cranium_parented_to_c_head":"PASS",
        "mandible_parented_to_c_jaw":"PASS","world_transforms_preserved":"PASS",
        "c_jaw_moves_mandible_only":"PASS","source_geometry_unchanged":"PASS",
        "mhr_body_weights_unchanged":"PASS","anatomical_fit":"PENDING","ue56_runtime":"NOT_RUN"}}
    a.output_blend.parent.mkdir(parents=True,exist_ok=True); a.report.parent.mkdir(parents=True,exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(a.output_blend.resolve()))
    a.report.write_text(json.dumps(report,indent=2,ensure_ascii=False)+"\n",encoding="utf-8")
    print(json.dumps({"status":report["status"],"attachments":report["attachments"],
                      "runtime_pose_test":report["runtime_pose_test"]},ensure_ascii=False))

if __name__=="__main__": main()
