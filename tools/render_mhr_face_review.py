#!/usr/bin/env python3
"""Render facial close-ups and inventory MHR LOD0 shape-key deltas.

Read-only audit: imports the official FBX into a disposable Blender scene,
does not save or modify the source asset, armature, bind pose or skin weights.
"""
from __future__ import annotations
import argparse
import json
import math
import sys
from pathlib import Path
import bpy
from mathutils import Vector

def bounds_world(obj):
    pts = [obj.matrix_world @ Vector(corner) for corner in obj.bound_box]
    return {
        "min": [min(p[i] for p in pts) for i in range(3)],
        "max": [max(p[i] for p in pts) for i in range(3)],
    }

def shape_key_inventory(mesh):
    keys = mesh.data.shape_keys
    if not keys:
        return []
    basis = keys.key_blocks[0]
    rows = []
    for key in list(keys.key_blocks)[1:]:
        changed = 0
        max_delta = 0.0
        sum_sq = 0.0
        for a, b in zip(basis.data, key.data):
            delta = (b.co - a.co).length
            if delta > 1e-8:
                changed += 1
                max_delta = max(max_delta, delta)
                sum_sq += delta * delta
        rows.append({
            "name": key.name,
            "changed_vertices": changed,
            "max_vertex_delta": round(max_delta, 9),
            "rms_vertex_delta": round(math.sqrt(sum_sq / max(1, len(basis.data))), 9),
            "value": float(key.value),
        })
    return rows

def point_camera(camera, target):
    camera.rotation_euler = (Vector(target) - camera.location).to_track_quat("-Z", "Y").to_euler()

def render_view(scene, mesh, center, width, height, output, label, direction):
    camera_data = bpy.data.cameras.new("MHR_FaceAudit_Camera")
    camera = bpy.data.objects.new("MHR_FaceAudit_Camera", camera_data)
    scene.collection.objects.link(camera)
    camera.location = Vector(center) + Vector(direction).normalized() * 2.8
    point_camera(camera, center)
    camera_data.type = "ORTHO"
    camera_data.ortho_scale = width
    scene.camera = camera

    light_data = bpy.data.lights.new("MHR_FaceAudit_Key", type="AREA")
    light = bpy.data.objects.new("MHR_FaceAudit_Key", light_data)
    scene.collection.objects.link(light)
    light.location = Vector(center) + Vector((1.0, -2.0, 1.5))
    light_data.energy = 500
    light_data.shape = "DISK"
    light_data.size = 3.0
    point_camera(light, center)

    scene.render.resolution_x = 1200
    scene.render.resolution_y = 1200
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.film_transparent = False
    scene.world.color = (0.025, 0.025, 0.025)
    scene.render.filepath = str(output / f"mhr_face_{label}.png")
    bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(camera, do_unlink=True)
    bpy.data.objects.remove(light, do_unlink=True)

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:])
    args.out.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.fbx(filepath=str(args.fbx.resolve()), use_anim=False, automatic_bone_orientation=False)
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    rigs = [o for o in bpy.context.scene.objects if o.type == "ARMATURE"]
    if len(meshes) != 1 or len(rigs) != 1:
        raise RuntimeError(f"Expected one mesh and one armature, found meshes={len(meshes)} rigs={len(rigs)}")
    mesh, rig = meshes[0], rigs[0]
    box = bounds_world(mesh)
    lo, hi = box["min"], box["max"]
    dims = [hi[i] - lo[i] for i in range(3)]
    if dims[2] <= 0:
        raise RuntimeError("Invalid mesh bounds")
    # Face crop is a review window, not a landmark claim. Its position and
    # scale are recorded so reviewers can correct it from the rendered image.
    face_center = [((lo[0] + hi[0]) * 0.5), ((lo[1] + hi[1]) * 0.5), hi[2] - dims[2] * 0.095]
    face_width = dims[0] * 0.34
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE_NEXT"
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.look = "Medium High Contrast"
    for mat in bpy.data.materials:
        mat.diffuse_color = (0.62, 0.58, 0.53, 1.0)
    # The FBX material is retained; no geometry or rig data is changed.
    views = [
        ("front", (0.0, -1.0, 0.0), face_width),
        ("profile_left", (-1.0, 0.0, 0.0), face_width),
        ("profile_right", (1.0, 0.0, 0.0), face_width),
        ("three_quarter", (-0.65, -0.76, 0.0), face_width * 1.12),
    ]
    for label, direction, width in views:
        render_view(scene, mesh, face_center, width, width, args.out, label, direction)
    report = {
        "schema_version": 1,
        "status": "PASS_FACE_REVIEW_RENDER",
        "source_fbx": args.fbx.name,
        "blender_version": bpy.app.version_string,
        "mesh": mesh.name,
        "vertex_count": len(mesh.data.vertices),
        "polygon_count": len(mesh.data.polygons),
        "shape_key_count": max(0, len(mesh.data.shape_keys.key_blocks) - 1) if mesh.data.shape_keys else 0,
        "shape_keys": shape_key_inventory(mesh),
        "mesh_world_bounds": box,
        "face_review_window": {
            "center_world": [round(x, 8) for x in face_center],
            "orthographic_width": round(face_width, 8),
            "note": "Initial visual crop only; not a measured anatomical landmark region."
        },
        "armature_bone_count": len(rig.data.bones),
        "armature": rig.name,
        "source_modified": False,
        "skin_weights_modified": False,
        "bind_pose_modified": False,
        "limitations": [
            "Shape-key names are reported exactly as imported; generic names are not assigned anatomical meanings.",
            "The crop is a visual review window, not an anatomical landmark measurement.",
            "No shape-key values are activated and no source mesh, rig, bind pose or weights are modified."
        ]
    }
    (args.out / "mhr_face_review_report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"status": report["status"], "shape_key_count": report["shape_key_count"], "bone_count": report["armature_bone_count"]}))
if __name__ == "__main__":
    main()
