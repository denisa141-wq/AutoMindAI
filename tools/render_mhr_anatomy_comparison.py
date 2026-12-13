"""Render side-by-side MHR bone proxy and preserved legacy muscle/connective-tissue meshes.

The preview is for visual inspection only. It does not retarget, rebind, or modify
source skin weights. Both imported source collections are retained in the saved
Blender scene; only preview proxy objects and display offsets are added.
"""
import argparse
import json
import sys
from pathlib import Path

import bpy
from mathutils import Vector


def material(name, color, roughness=0.62):
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    mat.diffuse_color = (*color, 1.0)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (*color, 1.0)
        bsdf.inputs["Roughness"].default_value = roughness
    return mat


def move_to_collection(obj, collection):
    for old in list(obj.users_collection):
        old.objects.unlink(obj)
    collection.objects.link(obj)


def import_glb(path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(path.resolve()))
    return [obj for obj in bpy.data.objects if obj not in before]


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser()
    parser.add_argument("--mhr", type=Path, required=True)
    parser.add_argument("--legacy", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args(argv)
    args.out.mkdir(parents=True, exist_ok=True)
    for path in (args.mhr, args.legacy):
        if not path.is_file():
            raise FileNotFoundError(path)

    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    mhr_objects = import_glb(args.mhr)
    legacy_objects = import_glb(args.legacy)
    mhr_rigs = [o for o in mhr_objects if o.type == "ARMATURE"]
    legacy_rigs = [o for o in legacy_objects if o.type == "ARMATURE"]
    if len(mhr_rigs) != 1 or len(mhr_rigs[0].data.bones) != 126:
        raise RuntimeError("Expected exactly one MHR armature with 126 bones")
    if len(legacy_rigs) != 1:
        raise RuntimeError("Expected exactly one legacy reference armature")

    scene = bpy.context.scene
    mhr_collection = bpy.data.collections.new("PRIMARY_MHR_126_BONE_PREVIEW")
    legacy_collection = bpy.data.collections.new("LEGACY_ANATOMY_66_REFERENCE_PREVIEW")
    proxy_collection = bpy.data.collections.new("MHR_RENDER_PROXY_ONLY")
    scene.collection.children.link(mhr_collection)
    scene.collection.children.link(legacy_collection)
    scene.collection.children.link(proxy_collection)
    for obj in mhr_objects:
        move_to_collection(obj, mhr_collection)
    for obj in legacy_objects:
        move_to_collection(obj, legacy_collection)

    # Keep both source imports intact in the scene. The MHR source body and
    # legacy skin are hidden only from this render so the rig/anatomy can be seen.
    for obj in mhr_objects:
        if obj.type == "MESH":
            obj.hide_render = True
    for obj in legacy_objects:
        if obj.type == "MESH":
            low = obj.name.lower()
            if not any(token in low for token in ("muscle", "tendon", "ligament")):
                obj.hide_render = True

    mhr_arm = mhr_rigs[0]
    points = []
    for bone in mhr_arm.data.bones:
        points.extend((mhr_arm.matrix_world @ bone.head_local,
                       mhr_arm.matrix_world @ bone.tail_local))
    low = Vector(tuple(min(p[i] for p in points) for i in range(3)))
    high = Vector(tuple(max(p[i] for p in points) for i in range(3)))
    center = (low + high) * 0.5
    span = max(high.x-low.x, high.y-low.y, high.z-low.z, 0.1)
    offset = span * 1.75

    # Renderable rods/spheres represent bone coordinates; they are not bones
    # and are placed in a dedicated preview-only collection.
    bone_mat = material("Preview_MHR_Cyan", (0.025, 0.48, 0.72))
    joint_mat = material("Preview_MHR_Joint", (0.95, 0.56, 0.12))
    for bone in mhr_arm.data.bones:
        head = mhr_arm.matrix_world @ bone.head_local
        tail = mhr_arm.matrix_world @ bone.tail_local
        head.x -= offset
        tail.x -= offset
        delta = tail - head
        if delta.length > 1e-7:
            bpy.ops.mesh.primitive_cylinder_add(
                vertices=12, radius=span*0.0055, depth=delta.length,
                location=(head+tail)*0.5)
            rod = bpy.context.object
            rod.name = "PREVIEW_ONLY_BONE_" + bone.name
            rod.rotation_euler = delta.to_track_quat("Z", "Y").to_euler()
            rod.data.materials.append(bone_mat)
            move_to_collection(rod, proxy_collection)
        for label, point in (("HEAD", head), ("TAIL", tail)):
            bpy.ops.mesh.primitive_uv_sphere_add(
                segments=10, ring_count=6, radius=span*0.004,
                location=point)
            joint = bpy.context.object
            joint.name = "PREVIEW_ONLY_" + label + "_" + bone.name
            joint.data.materials.append(joint_mat)
            move_to_collection(joint, proxy_collection)

    # Offset legacy collection as a whole for a readable side-by-side layout.
    for obj in legacy_objects:
        obj.location.x += offset
        if obj.type == "MESH":
            name = obj.name.lower()
            if "muscle" in name:
                color = (0.62, 0.075, 0.09)
            elif "tendon" in name:
                color = (0.88, 0.72, 0.28)
            elif "ligament" in name:
                color = (0.22, 0.58, 0.30)
            else:
                continue
            obj.data.materials.clear()
            obj.data.materials.append(material("Legacy_" + obj.name, color))

    # Include visible geometry from both sides when framing the camera.
    visible = [o for o in scene.objects if o.type == "MESH" and not o.hide_render]
    coords = []
    for obj in visible:
        for corner in obj.bound_box:
            coords.append(obj.matrix_world @ Vector(corner))
    if not coords:
        raise RuntimeError("No visible preview geometry found")
    lo = Vector(tuple(min(p[i] for p in coords) for i in range(3)))
    hi = Vector(tuple(max(p[i] for p in coords) for i in range(3)))
    frame_center = (lo + hi) * 0.5
    frame_span = max(hi.x-lo.x, hi.y-lo.y, hi.z-lo.z, 0.1)

    scene.render.engine = "BLENDER_EEVEE_NEXT"
    scene.render.resolution_x = 1800
    scene.render.resolution_y = 1400
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.view_settings.view_transform = "Standard"
    world = scene.world or bpy.data.worlds.new("AnatomyComparisonWorld")
    scene.world = world
    world.color = (0.018, 0.024, 0.032)

    light_data = bpy.data.lights.new("Comparison_Key", "AREA")
    light = bpy.data.objects.new("Comparison_Key", light_data)
    scene.collection.objects.link(light)
    light.location = frame_center + Vector((0, -frame_span*1.6, frame_span*1.5))
    light_data.energy = 3200
    light_data.shape = "DISK"
    light_data.size = frame_span

    camera_data = bpy.data.cameras.new("Anatomy_Comparison_Camera")
    camera = bpy.data.objects.new("Anatomy_Comparison_Camera", camera_data)
    scene.collection.objects.link(camera)
    camera.location = frame_center + Vector((0, -frame_span*3.0, frame_span*0.12))
    camera.rotation_euler = (frame_center-camera.location).to_track_quat("-Z", "Y").to_euler()
    camera_data.type = "ORTHO"
    camera_data.ortho_scale = frame_span * 1.18
    scene.camera = camera

    png = args.out / "mhr_legacy_anatomy_side_by_side.png"
    scene.render.filepath = str(png)
    bpy.ops.render.render(write_still=True)
    blend = args.out / "mhr_legacy_anatomy_side_by_side.blend"
    bpy.ops.wm.save_as_mainfile(filepath=str(blend))

    legacy_meshes = [o for o in legacy_objects if o.type == "MESH"]
    counts = {
        "mhr_bones": len(mhr_arm.data.bones),
        "legacy_bones": len(legacy_rigs[0].data.bones),
        "legacy_muscles": sum("muscle" in o.name.lower() for o in legacy_meshes),
        "legacy_tendons": sum("tendon" in o.name.lower() for o in legacy_meshes),
        "legacy_ligaments": sum("ligament" in o.name.lower() for o in legacy_meshes),
    }
    report = {
        "status": "VISUAL_PREVIEW_RENDERED_NOT_RETARGETED",
        "counts": counts,
        "image": png.name,
        "blend": blend.name,
        "layout": "MHR bone-coordinate proxy on left; legacy muscle/tendon/ligament meshes on right",
        "safety": {
            "source_glb_files_modified": False,
            "source_armatures_or_weights_modified": False,
            "weight_transfer_performed": False,
        },
        "limitations": [
            "MHR rods and joint spheres are render-only proxies at bone coordinates.",
            "Legacy anatomy remains attached to its 66-bone reference rig.",
            "The side-by-side offset is for presentation only, not anatomical calibration.",
            "This image does not prove skin-weight compatibility or UE5.6 deformation.",
        ],
    }
    (args.out / "mhr_legacy_anatomy_side_by_side_report.json").write_text(
        json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report))


if __name__ == "__main__":
    main()
