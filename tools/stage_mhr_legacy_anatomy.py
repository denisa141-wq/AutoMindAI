"""Read-only staging import of MHR-126 and legacy anatomy into separate collections."""
from __future__ import annotations
import argparse, json
from pathlib import Path
def clear_scene():
    import bpy
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)

def import_glb(path):
    import bpy
    if not path.is_file():
        raise FileNotFoundError(path)
    before=set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(path.resolve()))
    return [o for o in bpy.data.objects if o not in before]

def isolate(objects,name):
    import bpy
    collection=bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(collection)
    for obj in objects:
        for old in list(obj.users_collection):
            old.objects.unlink(obj)
        collection.objects.link(obj)
    return collection

def inventory(objects):
    rigs=[o for o in objects if o.type=="ARMATURE"]
    meshes=[o for o in objects if o.type=="MESH"]
    rig_rows=[{"name":a.name,"bone_count":len(a.data.bones),
               "bone_names":sorted(b.name for b in a.data.bones)} for a in rigs]
    mesh_rows=[]
    for mesh in meshes:
        mods=[m.object.name for m in mesh.modifiers if m.type=="ARMATURE" and m.object]
        groups={g.name for g in mesh.vertex_groups}
        bone_names=set().union(*(set(a.data.bones.keys()) for a in rigs)) if rigs else set()
        mesh_rows.append({"name":mesh.name,"vertex_count":len(mesh.data.vertices),
            "vertex_group_count":len(groups),"armature_modifiers":mods,
            "groups_without_matching_bone":sorted(groups-bone_names) if rigs else sorted(groups)})
    named={kind:sorted(o.name for o in objects if o.type=="MESH" and kind in o.name.lower())
           for kind in ("muscle","tendon","ligament")}
    return {"object_count":len(objects),"armatures":rig_rows,"meshes":mesh_rows,"anatomy_meshes":named}

def run(mhr_path,legacy_path,out_dir):
    import bpy
    out_dir.mkdir(parents=True,exist_ok=True)
    clear_scene()
    mhr_objects=import_glb(mhr_path)
    legacy_objects=import_glb(legacy_path)
    mhr_collection=isolate(mhr_objects,"PRIMARY_MHR_126_READ_ONLY")
    legacy_collection=isolate(legacy_objects,"LEGACY_ANATOMY_66_REFERENCE_ONLY")
    mhr=inventory(mhr_objects); legacy=inventory(legacy_objects)
    mhr_bones=set(mhr["armatures"][0]["bone_names"]) if len(mhr["armatures"])==1 else set()
    legacy_bones=set(legacy["armatures"][0]["bone_names"]) if len(legacy["armatures"])==1 else set()
    anatomy_count=sum(len(v) for v in legacy["anatomy_meshes"].values())
    report={"schema_version":1,"status":"STAGED_IMPORT_COMPATIBILITY_BLOCKED",
      "collections":{"primary":mhr_collection.name,"legacy_reference":legacy_collection.name},
      "mhr":mhr,"legacy_reference":legacy,
      "compatibility":{"mhr_bone_count_valid":len(mhr_bones)==126,
       "legacy_bone_count":len(legacy_bones),"legacy_anatomy_mesh_count":anatomy_count,
       "same_bone_names":mhr_bones==legacy_bones,"weight_transfer":"BLOCKED",
       "block_reason":"Different rig topology/rest transforms; no calibrated retarget solution is approved."},
      "safety":{"source_files_modified":False,"source_armatures_modified":False,
       "source_mesh_geometry_modified":False,"source_skin_weights_modified":False,
       "bind_matrices_modified":False,"weight_transfer_performed":False},
      "next_calibration":["Measure common anatomical coordinate frame.",
       "Calibrate pelvis and torso on disposable duplicates.",
       "Calibrate limbs, hands and feet region by region.",
       "Validate muscle/tendon/ligament attachments on disposable duplicates.",
       "Run deformation, symmetry and source-immutability tests before production transfer."]}
    if len(mhr_bones)!=126: raise RuntimeError(f"Expected MHR 126 bones, got {len(mhr_bones)}")
    if len(legacy["armatures"])!=1: raise RuntimeError("Expected exactly one legacy armature")
    if not anatomy_count: raise RuntimeError("No muscle/tendon/ligament meshes found")
    (out_dir/"mhr_legacy_anatomy_staging_report.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    bpy.ops.wm.save_as_mainfile(filepath=str(out_dir/"mhr_legacy_anatomy_staging.blend"))
    print(json.dumps({"status":report["status"],"mhr_bones":len(mhr_bones),
      "legacy_bones":len(legacy_bones),"muscles":len(legacy["anatomy_meshes"]["muscle"]),
      "tendons":len(legacy["anatomy_meshes"]["tendon"]),
      "ligaments":len(legacy["anatomy_meshes"]["ligament"]),"weight_transfer":"BLOCKED"}))
    return report

if __name__=="__main__":
    import sys
    argv=sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else sys.argv[1:]
    p=argparse.ArgumentParser()
    p.add_argument("--mhr",type=Path,required=True); p.add_argument("--legacy",type=Path,required=True)
    p.add_argument("--out",type=Path,required=True)
    a=p.parse_args(argv); run(a.mhr,a.legacy,a.out)
