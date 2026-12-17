#!/usr/bin/env python3
"""Build a non-destructive Blender staging scene for MHR-126 + Visible Human skull STL.

Run with Blender 4.2:
  blender --background --python tools/stage_visible_human_skull.py -- \
    --fbx /path/to/lod0.fbx \
    --cranial /path/to/SKULL_CRANIAL_MAXILLA.stl \
    --mandible /path/to/SKULL_MANDIBLE.stl \
    --out /path/to/skull-stage

The script intentionally does NOT align, parent, skin, repair, merge or deform
the STL meshes. Their coordinate frame is not yet established. It imports the
canonical MHR rig unchanged and produces a .blend file, a machine-readable
report, and orthographic skull-only views for landmark calibration.
"""
from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Vector

EXPECTED_BONES = 126
STL_OBJECTS = {
    "SKULL_CRANIAL_MAXILLA.stl": "VH_SKULL_CRANIAL_MAXILLA_SOURCE",
    "SKULL_MANDIBLE.stl": "VH_SKULL_MANDIBLE_SOURCE",
}


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser()
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--cranial", type=Path, required=True)
    parser.add_argument("--mandible", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    return parser.parse_args(argv)


def create_staging_scene():
    """Create and activate an isolated scene without touching user data.

    The original scene and its objects, meshes, materials, cameras and lights
    remain unchanged. Interactive mode gets a separate scene datablock. Blender
    background mode has no window, so it reuses the active scene and relies on
    dedicated staging collections; no existing objects are deleted.
    """
    window = bpy.context.window
    original_scene = bpy.context.scene
    if original_scene is None:
        raise RuntimeError(
            "Cannot create a safe staging context: Blender has no active scene. "
            "No existing scene data was modified."
        )

    if window is None:
        # Blender background mode has no window to switch. Keep the existing
        # scene intact and stage all imported objects in dedicated collections.
        # This is non-destructive, though not a separate scene datablock.
        staging_scene = original_scene
        staging_scene["staging_mode"] = "BACKGROUND_NON_DESTRUCTIVE_COLLECTIONS"
    else:
        staging_scene = bpy.data.scenes.new("AutoMindAI_Skull_Staging")
        try:
            window.scene = staging_scene
        except Exception:
            bpy.data.scenes.remove(staging_scene)
            raise
        staging_scene["staging_mode"] = "ISOLATED_SCENE"

    staging_scene["staging_scene"] = True
    staging_scene["preserved_original_scene"] = original_scene.name
    staging_scene["integration_status"] = "STAGING_ONLY — SOURCE COORDINATES PRESERVED"
    return staging_scene


def collection(name):
    result = bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(result)
    return result


def move_to(obj, target):
    for old in list(obj.users_collection):
        old.objects.unlink(obj)
    target.objects.link(obj)


def bounds_world(obj):
    points = [obj.matrix_world @ Vector(corner) for corner in obj.bound_box]
    lo = [min(p[i] for p in points) for i in range(3)]
    hi = [max(p[i] for p in points) for i in range(3)]
    return {"min": lo, "max": hi, "extent": [hi[i] - lo[i] for i in range(3)]}


def bounds_armature(armature):
    # Armature objects commonly have an empty object-level bounding box.
    # Measure actual rest-pose bone endpoints in world space instead.
    points = []
    for bone in armature.data.bones:
        points.append(armature.matrix_world @ Vector(bone.head_local))
        points.append(armature.matrix_world @ Vector(bone.tail_local))
    if not points:
        raise RuntimeError("MHR armature has no bones")
    lo = [min(p[i] for p in points) for i in range(3)]
    hi = [max(p[i] for p in points) for i in range(3)]
    return {"min": lo, "max": hi, "extent": [hi[i] - lo[i] for i in range(3)]}


def import_stl(path: Path, target):
    if not path.is_file():
        raise FileNotFoundError(path)
    before = set(bpy.context.scene.objects)
    try:
        bpy.ops.preferences.addon_enable(module="io_mesh_stl")
    except Exception:
        pass
    if hasattr(bpy.ops.wm, "stl_import"):
        bpy.ops.wm.stl_import(filepath=str(path.resolve()))
    elif hasattr(bpy.ops.import_mesh, "stl"):
        bpy.ops.import_mesh.stl(filepath=str(path.resolve()))
    else:
        raise RuntimeError("Blender STL importer is unavailable; enable io_mesh_stl")
    created = [obj for obj in bpy.context.scene.objects if obj not in before]
    meshes = [obj for obj in created if obj.type == "MESH"]
    if len(meshes) != 1:
        raise RuntimeError(f"{path.name}: expected one imported mesh, got {len(meshes)}")
    obj = meshes[0]
    obj.name = STL_OBJECTS.get(path.name, path.stem + "_SOURCE")
    obj.data.name = obj.name + "_IMMUTABLE_MESH"
    move_to(obj, target)
    obj["source_file"] = path.name
    obj["source_frame_status"] = "UNKNOWN — DO NOT ALIGN OR DEFORM"
    obj["source_mesh_immutable"] = True
    return obj


def create_material(name, color):
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = (*color, 1.0)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (*color, 1.0)
        bsdf.inputs["Roughness"].default_value = 0.62
    return mat


def render_skull_views(objects, out_dir: Path):
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE_NEXT"
    scene.render.resolution_x = 1200
    scene.render.resolution_y = 1200
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.film_transparent = False
    scene.view_settings.view_transform = "Standard"
    scene.render.image_settings.color_mode = "RGBA"
    world = scene.world or bpy.data.worlds.new("SkullStageWorld")
    scene.world = world
    world.color = (0.035, 0.04, 0.05)

    all_points = []
    for obj in objects:
        all_points.extend(obj.matrix_world @ Vector(c) for c in obj.bound_box)
    low = Vector(tuple(min(p[i] for p in all_points) for i in range(3)))
    high = Vector(tuple(max(p[i] for p in all_points) for i in range(3)))
    center = (low + high) * 0.5
    span = max(high[i] - low[i] for i in range(3))
    span = max(span, 1.0)

    light_data = bpy.data.lights.new("SkullStage_Area", "AREA")
    light = bpy.data.objects.new("SkullStage_Area", light_data)
    scene.collection.objects.link(light)
    light.location = center + Vector((span, -span * 1.7, span * 1.3))
    light_data.energy = max(900.0, span * span * 5.0)
    light_data.shape = "DISK"
    light_data.size = span

    camera_data = bpy.data.cameras.new("SkullStage_Camera")
    camera = bpy.data.objects.new("SkullStage_Camera", camera_data)
    scene.collection.objects.link(camera)
    camera_data.type = "ORTHO"
    camera_data.ortho_scale = span * 1.22
    scene.camera = camera

    # These are views in the files' original shared numeric coordinates,
    # not anatomical front/side labels. Axis metadata remains unknown.
    views = {
        "axis_X_positive": (1, 0, 0),
        "axis_X_negative": (-1, 0, 0),
        "axis_Y_positive": (0, 1, 0),
        "axis_Y_negative": (0, -1, 0),
        "axis_Z_positive": (0, 0, 1),
        "axis_Z_negative": (0, 0, -1),
    }
    for label, direction in views.items():
        direction = Vector(direction)
        camera.location = center + direction * span * 3.2
        camera.rotation_euler = (center - camera.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = str((out_dir / f"skull_{label}.png").resolve())
        bpy.ops.render.render(write_still=True)

    bpy.data.objects.remove(camera, do_unlink=True)
    bpy.data.cameras.remove(camera_data)
    bpy.data.objects.remove(light, do_unlink=True)
    bpy.data.lights.remove(light_data)


def main():
    args = parse_args()
    for path in (args.fbx, args.cranial, args.mandible):
        if not path.is_file():
            raise FileNotFoundError(path)
    args.out.mkdir(parents=True, exist_ok=True)
    scene = create_staging_scene()
    scene.unit_settings.system = "METRIC"
    scene["mhr_source_immutable"] = True

    mhr_collection = collection("MHR_126_SOURCE_IMMUTABLE")
    skull_collection = collection("REFERENCE_EXTERNAL_ANATOMY/USER_SKULL_VISIBLE_HUMAN_PENDING")
    bpy.ops.import_scene.fbx(filepath=str(args.fbx.resolve()), use_anim=False,
                             automatic_bone_orientation=False)
    imported = list(scene.objects)
    armatures = [obj for obj in imported if obj.type == "ARMATURE"]
    meshes = [obj for obj in imported if obj.type == "MESH"]
    if len(armatures) != 1:
        raise RuntimeError(f"Expected one MHR armature, found {len(armatures)}")
    armature = armatures[0]
    if len(armature.data.bones) != EXPECTED_BONES:
        raise RuntimeError(f"Expected MHR-126, found {len(armature.data.bones)} bones")
    if not any(b.name == "c_head" for b in armature.data.bones):
        raise RuntimeError("Canonical MHR bone c_head is missing")
    if not any(b.name == "c_jaw" for b in armature.data.bones):
        raise RuntimeError("Canonical MHR bone c_jaw is missing")
    for obj in imported:
        move_to(obj, mhr_collection)
        obj["source_asset"] = "Official Meta MHR v1.0.1 LOD0 FBX"
        obj["source_immutable"] = True
        if obj.type == "MESH":
            obj.hide_render = True

    cranial = import_stl(args.cranial, skull_collection)
    mandible = import_stl(args.mandible, skull_collection)
    cranial.data.materials.append(create_material("VH_Cranial_Reference", (0.68, 0.72, 0.78)))
    mandible.data.materials.append(create_material("VH_Mandible_Reference", (0.82, 0.55, 0.28)))

    # No transforms, parenting, constraints, armature modifiers, or weight transfer.
    report = {
        "schema": "automindai.visible_human_skull_staging",
        "schema_version": 1,
        "status": "STAGED_UNALIGNED",
        "blender_version": bpy.app.version_string,
        "mhr": {
            "source": str(args.fbx.name),
            "bone_count": len(armature.data.bones),
            "head_bone": "c_head",
            "jaw_bone": "c_jaw",
            "bounds_world": bounds_armature(armature),
            "source_meshes": [{"name": o.name, "bounds_world": bounds_world(o),
                               "vertex_count": len(o.data.vertices)} for o in meshes],
        },
        "skull": [
            {"name": cranial.name, "source_file": args.cranial.name,
             "bounds_world": bounds_world(cranial), "vertex_count": len(cranial.data.vertices),
             "polygon_count": len(cranial.data.polygons)},
            {"name": mandible.name, "source_file": args.mandible.name,
             "bounds_world": bounds_world(mandible), "vertex_count": len(mandible.data.vertices),
             "polygon_count": len(mandible.data.polygons)},
        ],
        "alignment": {
            "performed": False,
            "reason": "STL units, axes, handedness, origin and anatomical landmarks are not established.",
            "next_step": "Landmark-based rigid registration to MHR c_head on a disposable scene copy.",
        },
        "safeguards": {
            "mhr_bone_count_unchanged": True,
            "mhr_bind_pose_modified": False,
            "mhr_skin_weights_modified": False,
            "source_stl_vertices_modified": False,
            "parenting_or_constraints_added": False,
            "weight_transfer_performed": False,
            "runtime_deformation_enabled": False,
        },
    }
    report_path = args.out / "visible_human_skull_staging_report.json"
    report_path.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    render_skull_views([cranial, mandible], args.out)
    blend_path = args.out / "automindai_mhr126_visible_human_skull_staging.blend"
    bpy.ops.wm.save_as_mainfile(filepath=str(blend_path.resolve()))
    print(json.dumps({"status": report["status"], "report": str(report_path),
                      "blend": str(blend_path), "bone_count": len(armature.data.bones)},
                     ensure_ascii=False))


if __name__ == "__main__":
    main()
