"""Build a non-destructive MHR-126/skull measurement scene; never attach or edit source rigs."""
from __future__ import annotations
import argparse, hashlib, json, math, sys
from pathlib import Path
import bpy
from mathutils import Vector
JOINTS = ("c_head", "c_jaw")


def digest(value):
    raw = json.dumps(value, sort_keys=True, separators=(",", ":"), allow_nan=False).encode()
    return hashlib.sha256(raw).hexdigest()


def matrix_rows(m):
    rows = [[float(m[r][c]) for c in range(4)] for r in range(4)]
    if not all(math.isfinite(x) for row in rows for x in row):
        raise RuntimeError("Non-finite transform matrix")
    return rows


def vector(v):
    result = [float(x) for x in v]
    if not all(math.isfinite(x) for x in result):
        raise RuntimeError("Non-finite vector")
    return result


def bounds(obj):
    points = [obj.matrix_world @ Vector(c) for c in obj.bound_box]
    xyz = [vector(p) for p in points]
    lo = [min(p[i] for p in xyz) for i in range(3)]
    hi = [max(p[i] for p in xyz) for i in range(3)]
    dims = [hi[i] - lo[i] for i in range(3)]
    if any(not math.isfinite(x) or x <= 0 for x in dims):
        raise RuntimeError(f"Invalid mesh bounds: {obj.name}")
    return {"min": lo, "max": hi, "dimensions": dims, "center": [(lo[i]+hi[i])/2 for i in range(3)]}


def rig_state(armature, meshes):
    bones = [{"name": b.name, "parent": b.parent.name if b.parent else None,
              "deform": bool(b.use_deform), "matrix": matrix_rows(b.matrix_local),
              "head": vector(b.head_local), "tail": vector(b.tail_local)}
             for b in sorted(armature.data.bones, key=lambda x: x.name)]
    weights = []
    geometry = []
    for obj in sorted(meshes, key=lambda x: x.name):
        groups = {g.index: g.name for g in obj.vertex_groups}
        weights.append({"mesh": obj.name, "groups": sorted(groups.values()),
                        "weights": [[(groups.get(a.group, f"invalid:{a.group}"), float(a.weight).hex())
                                     for a in sorted(v.groups, key=lambda x: (groups.get(x.group, ""), x.group))]
                                    for v in obj.data.vertices],
                        "modifiers": [(m.name, m.type, m.object.name if m.type == "ARMATURE" and m.object else None)
                                      for m in obj.modifiers]})
        geometry.append({"mesh": obj.name, "matrix": matrix_rows(obj.matrix_world),
                         "vertices": [[float(c).hex() for c in v.co] for v in obj.data.vertices],
                         "polygons": [list(p.vertices) for p in obj.data.polygons],
                         "shape_keys": [{"name": k.name, "coords": [[float(c).hex() for c in v.co] for v in k.data]}
                                        for k in obj.data.shape_keys.key_blocks] if obj.data.shape_keys else []})
    return {"joints": digest(bones), "weights": digest(weights), "geometry": digest(geometry)}, bones


def find_mesh(meshes, name):
    found = [o for o in meshes if o.name.casefold() == name or o.name.casefold().startswith(name + ".")]
    if len(found) != 1 or not found[0].data.vertices or not found[0].data.polygons:
        raise RuntimeError(f"Expected exactly one non-empty {name} mesh; found {[o.name for o in found]}")
    obj = found[0]
    if not all(math.isfinite(float(c)) for v in obj.data.vertices for c in v.co):
        raise RuntimeError(f"Non-finite coordinates in {obj.name}")
    if abs(obj.matrix_world.to_3x3().determinant()) <= 1e-12:
        raise RuntimeError(f"Singular transform on {obj.name}")
    return obj



def render_visual_previews(output_dir, target):
    """Render fixed orthographic review views without changing source mesh or rig data."""
    output_dir.mkdir(parents=True, exist_ok=True)
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE_NEXT"
    scene.render.resolution_x = 1200
    scene.render.resolution_y = 1200
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.film_transparent = False
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.resolution_percentage = 100
    scene.render.filepath = str((output_dir / "skull_mhr_front.png").resolve())
    scene.render.image_settings.color_depth = "8"
    scene.render.image_settings.compression = 20
    scene.view_settings.view_transform = "AgX"
    if scene.world is None:
        scene.world = bpy.data.worlds.new("ReviewWorld")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.055, 0.065, 0.08, 1.0)
    scene.world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.8

    light_data = bpy.data.lights.new("ReviewKey", type="AREA")
    light_data.energy = 900
    light_data.shape = "DISK"
    light_data.size = 1.5
    light = bpy.data.objects.new("ReviewKey", light_data)
    scene.collection.objects.link(light)
    light.location = (2.5, -3.0, 3.2)
    light.rotation_euler = (Vector(target) - light.location).to_track_quat("-Z", "Y").to_euler()

    fill_data = bpy.data.lights.new("ReviewFill", type="AREA")
    fill_data.energy = 450
    fill_data.size = 2.0
    fill = bpy.data.objects.new("ReviewFill", fill_data)
    scene.collection.objects.link(fill)
    fill.location = (-2.0, -1.5, 1.8)
    fill.rotation_euler = (Vector(target) - fill.location).to_track_quat("-Z", "Y").to_euler()

    camera_data = bpy.data.cameras.new("ReviewCamera")
    camera_data.type = "ORTHO"
    camera_data.ortho_scale = 0.38
    camera = bpy.data.objects.new("ReviewCamera", camera_data)
    scene.collection.objects.link(camera)
    scene.camera = camera
    views = {
        "front": (0.0, -1.2, target[2]),
        "left": (-1.2, 0.0, target[2]),
        "right": (1.2, 0.0, target[2]),
        "top": (0.0, 0.0, target[2] + 1.2),
    }
    outputs = []
    for view, position in views.items():
        camera.location = position
        camera.rotation_euler = (Vector(target) - camera.location).to_track_quat("-Z", "Y").to_euler()
        path = (output_dir / f"skull_mhr_{view}.png").resolve()
        scene.render.filepath = str(path)
        bpy.ops.render.render(write_still=True)
        if not path.is_file() or path.stat().st_size < 1000:
            raise RuntimeError(f"Visual preview was not created: {path}")
        outputs.append({"view": view, "file": path.name, "bytes": path.stat().st_size})
    return outputs

def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    p = argparse.ArgumentParser(description=__doc__)
    for arg in ("mhr-fbx", "skull-glb", "output-blend", "report"):
        p.add_argument("--" + arg, type=Path, required=True)
    a = p.parse_args(argv)
    for source in (a.mhr_fbx, a.skull_glb):
        if not source.is_file(): p.error(f"Input file not found: {source}")
    outputs = {a.output_blend.resolve(), a.report.resolve()}
    sources = {a.mhr_fbx.resolve(), a.skull_glb.resolve()}
    if len(outputs) != 2 or outputs & sources:
        p.error("Output paths must be distinct and must not overwrite source assets")
    bpy.ops.object.select_all(action="SELECT"); bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.fbx(filepath=str(a.mhr_fbx.resolve()), use_anim=False)
    mhr_objects = list(bpy.context.scene.objects)
    rigs = [o for o in mhr_objects if o.type == "ARMATURE"]
    meshes = [o for o in mhr_objects if o.type == "MESH"]
    if len(rigs) != 1 or not meshes: raise RuntimeError("MHR FBX must contain one armature and at least one mesh")
    rig = rigs[0]
    if len(rig.data.bones) != 126: raise RuntimeError(f"Expected MHR-126; found {len(rig.data.bones)}")
    missing = [n for n in JOINTS if rig.data.bones.get(n) is None]
    if missing: raise RuntimeError(f"Missing required MHR joints: {missing}")
    before, bone_rows = rig_state(rig, meshes)
    before_objects = {o.as_pointer() for o in bpy.context.scene.objects}
    bpy.ops.import_scene.gltf(filepath=str(a.skull_glb.resolve()))
    added = [o for o in bpy.context.scene.objects if o.as_pointer() not in before_objects]
    skull_meshes = [o for o in added if o.type == "MESH"]
    cranium, mandible = find_mesh(skull_meshes, "skull"), find_mesh(skull_meshes, "mandible")
    if cranium == mandible or cranium.data == mandible.data: raise RuntimeError("Cranium and mandible must remain separate meshes")
    after, after_bones = rig_state(rig, meshes)
    if before != after or bone_rows != after_bones: raise RuntimeError("MHR bones, rest pose, weights or geometry changed during import")
    joints = {}
    for name in JOINTS:
        b = rig.data.bones[name]
        joints[name] = {"parent": b.parent.name if b.parent else None,
                        "rest_world_matrix": matrix_rows(rig.matrix_world @ b.matrix_local),
                        "head_world": vector(rig.matrix_world @ b.head_local),
                        "tail_world": vector(rig.matrix_world @ b.tail_local)}
    mesh_rows = [{"name": o.name, "vertices": len(o.data.vertices), "polygons": len(o.data.polygons),
                  "bounds_world": bounds(o), "world_matrix": matrix_rows(o.matrix_world)} for o in (cranium, mandible)]
    report = {"schema_version": 2, "status": "MEASUREMENT_SCENE_BUILT_NO_ATTACHMENT",
      "blender_version": bpy.app.version_string,
      "source_files": {"mhr_fbx": a.mhr_fbx.name, "skull_glb": a.skull_glb.name},
      "mhr": {"armature": rig.name, "joint_count": len(rig.data.bones),
        "joint_signature_sha256": before["joints"], "skin_weight_signature_sha256": before["weights"],
        "mesh_geometry_signature_sha256": before["geometry"], "joints": joints},
      "skull_reference": {"mesh_objects": mesh_rows, "cranium_object": cranium.name, "mandible_object": mandible.name},
      "attachment": {"cranium_target": "c_head", "mandible_target": "c_jaw", "transforms_calibrated": False,
        "objects_parented": False, "weights_transferred": False, "meshes_welded": False,
        "reason": "No reviewed anatomical landmarks or approved transforms supplied."},
      "validation": {"mhr_126_immutable_contract": "PASS", "mhr_joint_signature_stable_during_import": "PASS",
        "mhr_skin_weights_stable_during_import": "PASS", "mhr_mesh_geometry_stable_during_import": "PASS",
        "separate_nonempty_skull_and_mandible": "PASS", "neutral_alignment": "PENDING_REVIEW",
        "jaw_articulation": "PENDING", "facial_runtime": "NOT_TESTED", "blender_visual_review": "PENDING", "ue56_runtime": "PENDING"}}
    a.output_blend.parent.mkdir(parents=True, exist_ok=True); a.report.parent.mkdir(parents=True, exist_ok=True)
    preview_rows = render_visual_previews(a.output_blend.parent / "previews", mesh_rows[0]["bounds_world"]["center"])
    report["visual_previews"] = preview_rows
    report["validation"]["visual_preview_render"] = "PASS"
    bpy.ops.wm.save_as_mainfile(filepath=str(a.output_blend.resolve()))
    tmp = a.report.with_name(a.report.name + ".tmp")
    tmp.write_text(json.dumps(report, ensure_ascii=False, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    tmp.replace(a.report)
    print(json.dumps({"status": report["status"], "joint_count": 126, "signatures": before, "attachment_created": False}))
    return 0

if __name__ == "__main__": raise SystemExit(main())
