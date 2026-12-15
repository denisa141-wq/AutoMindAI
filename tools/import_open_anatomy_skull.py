"""Extract licensed skull and mandible meshes as a non-destructive anatomy reference layer."""
import argparse, hashlib, json, math, sys
from pathlib import Path
SOURCE_COMMIT = "c050aa7b1bc56ceed668199b01ea017341928d7b"
EXPECTED_KEYS = ("skull", "mandible")
def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""): digest.update(chunk)
    return digest.hexdigest()
def object_bounds(objects):
    from mathutils import Vector
    points = [obj.matrix_world @ Vector(corner) for obj in objects if obj.type == "MESH" for corner in obj.bound_box]
    if not points: raise RuntimeError("Extracted anatomy has no mesh bounds")
    return {"min": [min(p[i] for p in points) for i in range(3)], "max": [max(p[i] for p in points) for i in range(3)]}
def main():
    import bpy
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args(argv)
    if not args.source.is_file(): raise FileNotFoundError(args.source)
    args.output.parent.mkdir(parents=True, exist_ok=True); args.report.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="SELECT"); bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.gltf(filepath=str(args.source.resolve()))
    all_objects = list(bpy.context.scene.objects); selected = []; matched = {}
    for key in EXPECTED_KEYS:
        candidates = [o for o in all_objects if o.type == "MESH" and (o.name.casefold() == key or o.name.casefold().endswith("_" + key) or o.name.casefold().startswith(key + "."))]
        if not candidates:
            for parent in [o for o in all_objects if o.type != "MESH" and o.name.casefold() == key]:
                stack = list(parent.children)
                while stack:
                    child = stack.pop()
                    if child.type == "MESH": candidates.append(child)
                    stack.extend(child.children)
        if not candidates:
            raise RuntimeError("Required catalog object '%s' not found; imported meshes: %s" % (key, [o.name for o in all_objects if o.type == "MESH"]))
        matched[key] = sorted({o.name for o in candidates}); selected.extend(candidates)
    selected = list({o.name: o for o in selected}.values()); rows = []
    for obj in selected:
        if not obj.data.vertices or not obj.data.polygons: raise RuntimeError("Empty mesh: " + obj.name)
        if any(not math.isfinite(float(c)) for vertex in obj.data.vertices for c in vertex.co): raise RuntimeError("Non-finite vertex coordinate: " + obj.name)
        rows.append({"name": obj.name, "vertices": len(obj.data.vertices), "triangles": sum(max(0, len(p.vertices)-2) for p in obj.data.polygons), "materials": [s.material.name if s.material else None for s in obj.material_slots]})
    bpy.ops.object.select_all(action="DESELECT")
    for obj in selected: obj.select_set(True)
    bpy.context.view_layer.objects.active = selected[0]
    bpy.ops.export_scene.gltf(filepath=str(args.output.resolve()), export_format="GLB", use_selection=True, export_apply=False)
    if not args.output.is_file() or args.output.stat().st_size <= 20: raise RuntimeError("Blender did not produce a valid skull reference GLB")
    report = {"status":"PASS_EXTRACTION","source_repository":"https://github.com/MervinR07/open-anatomy-3d","source_commit":SOURCE_COMMIT,"source_file":args.source.name,"source_sha256":sha256(args.source),"license":"CC BY 4.0","attribution_required":True,"catalog_keys":list(EXPECTED_KEYS),"matched_objects":matched,"mesh_objects":rows,"mesh_count":len(rows),"bounds_blender_world":object_bounds(selected),"blender_version":bpy.app.version_string,"output_file":args.output.name,"output_bytes":args.output.stat().st_size,"integration_policy":{"separate_anatomy_reference_layer":True,"bound_to_mhr":False,"mhr_126_bone_rig_modified":False,"facial_rig_modified":False,"skin_weights_modified":False,"jaw_articulation_binding":"not implemented; mandible retained separately"},"limitations":["Educational visualization asset, not clinically validated.","Visual inspection and UE 5.6 import validation are required.","No automatic fit, skinning, retargeting, or MHR bone modification is performed."]}
    args.report.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"status":report["status"],"mesh_count":report["mesh_count"],"output":str(args.output)}))
    return 0
if __name__ == "__main__": raise SystemExit(main())
