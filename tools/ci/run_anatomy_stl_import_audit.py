import bpy, json, runpy, sys
from pathlib import Path

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
if len(args) != 4:
    raise SystemExit("usage: -- <scene.blend> <import_script.py> <output_dir> <report.json>")
scene_path, import_script, output_dir, report_path = map(Path, args)
output_dir.mkdir(parents=True, exist_ok=True)
report_path.parent.mkdir(parents=True, exist_ok=True)

bpy.ops.wm.open_mainfile(filepath=str(scene_path))
arm = bpy.data.objects.get("body_world")
if arm is None or arm.type != "ARMATURE" or len(arm.data.bones) != 126:
    raise RuntimeError("Base scene must contain body_world armature with exactly 126 bones")

before = {o.name for o in bpy.data.objects}
runpy.run_path(str(import_script))
arm_after = bpy.data.objects.get("body_world")
if arm_after is None or arm_after.type != "ARMATURE" or len(arm_after.data.bones) != 126:
    raise RuntimeError("MHR-126 armature changed or disappeared during import")

imported = []
for obj in bpy.data.objects:
    if obj.get("source_file") and obj.get("anatomical_side"):
        imported.append({
            "name": obj.name,
            "source_file": obj.get("source_file"),
            "side": obj.get("anatomical_side"),
            "registration_status": obj.get("registration_status"),
            "rig_binding_status": obj.get("rig_binding_status"),
            "type": obj.type
        })
if not imported:
    raise RuntimeError("No anatomy STL objects were imported")
if any(x["registration_status"] != "UNREGISTERED_SOURCE_COORDINATES_PRESERVED" for x in imported):
    raise RuntimeError("Unexpected registration status on imported anatomy")
if any(x["rig_binding_status"] != "NOT_BOUND_TO_MHR126" for x in imported):
    raise RuntimeError("Unexpected rig binding status; automatic skinning is prohibited")

source_keys = [(x["side"], x["source_file"]) for x in imported]
if len(source_keys) != len(set(source_keys)):
    raise RuntimeError("Duplicate source side/file pairs detected")

# Preserve the original source scene: save only to the CI output directory.
saved_scene = output_dir / "AutoMindAI_anatomy_import_test.blend"
bpy.ops.wm.save_as_mainfile(filepath=str(saved_scene))
report = {
    "status": "PASS",
    "blender_version": bpy.app.version_string,
    "base_scene": scene_path.name,
    "mhr_armature": "body_world",
    "mhr_bone_count": len(arm_after.data.bones),
    "imported_object_count": len(imported),
    "by_side": {side: sum(1 for x in imported if x["side"] == side) for side in ("Left", "Right")},
    "duplicate_source_pairs": 0,
    "automatic_skinning": False,
    "coordinate_registration": False,
    "original_scene_modified": False,
    "imported_objects": imported
}
report_path.write_text(json.dumps(report, indent=2), encoding="utf-8")
print(json.dumps({k:v for k,v in report.items() if k != "imported_objects"}, indent=2))
