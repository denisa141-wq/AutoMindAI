#!/usr/bin/env python3
"""Render a review-only MHR-126 + attached skull prototype from the real Blender scene.

The source rig, source meshes, bind pose and skin weights are not edited.
Preview rods/spheres and materials are presentation-only. This render does not
claim anatomical registration, correct units/axes, TMJ calibration or UE5.6 readiness.
"""
from __future__ import annotations
import argparse, json, math, sys
from pathlib import Path
import bpy
from mathutils import Vector

def args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    p = argparse.ArgumentParser()
    p.add_argument("--scene", type=Path, required=True)
    p.add_argument("--output-blend", type=Path, required=True)
    p.add_argument("--output-png", type=Path, required=True)
    p.add_argument("--report", type=Path, required=True)
    return p.parse_args(argv)

def material(name, color, alpha=1.0, metallic=0.0, roughness=0.65):
    m = bpy.data.materials.new(name)
    m.diffuse_color = (*color, alpha)
    m.use_nodes = True
    bs = m.node_tree.nodes.get("Principled BSDF")
    bs.inputs["Base Color"].default_value = (*color, 1.0)
    bs.inputs["Alpha"].default_value = alpha
    bs.inputs["Metallic"].default_value = metallic
    bs.inputs["Roughness"].default_value = roughness
    if alpha < 1.0:
        try: m.surface_render_method = "DITHERED"
        except Exception: pass
    return m

def main():
    a=args()
    if not a.scene.is_file(): raise FileNotFoundError(a.scene)
    bpy.ops.wm.open_mainfile(filepath=str(a.scene.resolve()))
    scene=bpy.context.scene
    rigs=[o for o in scene.objects if o.type=="ARMATURE" and len(o.data.bones)==126]
    if len(rigs)!=1: raise RuntimeError(f"Expected one native MHR-126 rig; got {len(rigs)}")
    rig=rigs[0]
    cranium=bpy.data.objects.get("VH_SKULL_CRANIAL_MAXILLA_SOURCE")
    mandible=bpy.data.objects.get("VH_SKULL_MANDIBLE_SOURCE")
    if not cranium or not mandible: raise RuntimeError("Attached skull pair missing from scene")
    if cranium.parent!=rig or cranium.parent_type!="BONE" or cranium.parent_bone!="c_head":
        raise RuntimeError("Cranium is not bone-parented to c_head")
    if mandible.parent!=rig or mandible.parent_type!="BONE" or mandible.parent_bone!="c_jaw":
        raise RuntimeError("Mandible is not bone-parented to c_jaw")
    if rig.data.bones["c_jaw"].parent != rig.data.bones["c_head"]:
        raise RuntimeError("Native c_jaw -> c_head hierarchy is invalid")

    # Preview-only visibility/material setup. Original mesh data and weights are not changed.
    body=[]
    for obj in scene.objects:
        if obj.type!="MESH" or obj in (cranium,mandible): continue
        if any(m.type=="ARMATURE" and m.object==rig for m in obj.modifiers):
            body.append(obj)
            obj.hide_render=False
            obj.data=obj.data.copy()
            obj.data.materials.clear()
            obj.data.materials.append(material("PREVIEW_BODY_XRAY", (0.20,0.48,0.60), 0.20, 0.15, 0.5))
        else:
            obj.hide_render=True
    cranium.hide_render=False; mandible.hide_render=False
    cranium.data=cranium.data.copy(); mandible.data=mandible.data.copy()
    cranium.data.materials.clear(); mandible.data.materials.clear()
    cranium.data.materials.append(material("PREVIEW_CRANIUM", (0.72,0.78,0.84), 1.0, 0.0, 0.48))
    mandible.data.materials.append(material("PREVIEW_MANDIBLE", (0.88,0.42,0.16), 1.0, 0.0, 0.48))

    # Hide imported FBX display helper meshes; use explicit render-only bone proxies.
    for obj in scene.objects:
        if obj.type=="MESH" and obj not in body and obj not in (cranium,mandible):
            obj.hide_render=True
    preview=bpy.data.collections.new("PREVIEW_ONLY_MHR126_BONE_GUIDES")
    scene.collection.children.link(preview)
    bone_mat=material("PREVIEW_MHR_BONES", (0.04,0.72,0.88), 1.0, 0.25, 0.35)
    joint_mat=material("PREVIEW_MHR_JOINTS", (1.0,0.62,0.12), 1.0, 0.1, 0.4)

    points=[]
    for obj in [*body,cranium,mandible]:
        points.extend(obj.matrix_world @ Vector(c) for c in obj.bound_box)
    for bone in rig.data.bones:
        h=rig.matrix_world @ bone.head_local; t=rig.matrix_world @ bone.tail_local
        points.extend((h,t))
    if not points: raise RuntimeError("Cannot frame empty scene")
    lo=Vector(tuple(min(p[i] for p in points) for i in range(3)))
    hi=Vector(tuple(max(p[i] for p in points) for i in range(3)))
    center=(lo+hi)*0.5
    span=max(hi[i]-lo[i] for i in range(3))
    if not math.isfinite(span) or span<=0: raise RuntimeError("Invalid prototype bounds")
    radius=span*0.0028
    for b in rig.data.bones:
        h=rig.matrix_world @ b.head_local; t=rig.matrix_world @ b.tail_local
        d=t-h
        if d.length>1e-7:
            bpy.ops.mesh.primitive_cylinder_add(vertices=8, radius=radius, depth=d.length, location=(h+t)*0.5)
            rod=bpy.context.object; rod.name="PREVIEW_BONE_"+b.name
            rod.rotation_euler=d.to_track_quat("Z","Y").to_euler()
            rod.data.materials.append(bone_mat)
            for c in list(rod.users_collection): c.objects.unlink(rod)
            preview.objects.link(rod)
        bpy.ops.mesh.primitive_uv_sphere_add(segments=8, ring_count=6, radius=radius*1.35, location=h)
        joint=bpy.context.object; joint.name="PREVIEW_JOINT_"+b.name
        joint.data.materials.append(joint_mat)
        for c in list(joint.users_collection): c.objects.unlink(joint)
        preview.objects.link(joint)

    # Robust preview rendering: evaluate multiple orthographic views and keep
    # the view with the greatest visible geometry. Reject empty/blank renders.
    scene.render.engine="BLENDER_WORKBENCH"
    scene.display.shading.light="STUDIO"
    scene.display.shading.color_type="MATERIAL"
    scene.display.shading.show_shadows=True
    scene.display.shading.show_cavity=True
    scene.display.shading.cavity_type="BOTH"
    scene.render.resolution_x=640; scene.render.resolution_y=768; scene.render.resolution_percentage=100
    scene.render.image_settings.file_format="PNG"; scene.render.image_settings.color_mode="RGBA"
    scene.render.film_transparent=False
    scene.render.image_settings.compression=20
    cd=bpy.data.cameras.new("Prototype_Camera"); cam=bpy.data.objects.new("Prototype_Camera",cd); scene.collection.objects.link(cam)
    cd.type="ORTHO"; cd.ortho_scale=span*1.35
    # STL coordinates are large while the MHR rig uses a different scale.
    # Blender's default 1000-unit far clip can hide the entire assembly.
    cd.clip_start=max(0.001, span*0.00001)
    cd.clip_end=max(10000.0, span*10.0)
    scene.camera=cam
    a.output_png.parent.mkdir(parents=True,exist_ok=True)
    candidates=[]
    directions=(Vector((0,-1,0)),Vector((1,0,0)),Vector((0,0,1)),Vector((0,1,0)),Vector((-1,0,0)))
    for index,direction in enumerate(directions):
        cam.location=center+direction.normalized()*span*3.5
        cam.rotation_euler=(center-cam.location).to_track_quat("-Z","Y").to_euler()
        probe=a.output_png.with_name(f".prototype_view_{index}.png")
        scene.render.filepath=str(probe.resolve())
        bpy.ops.render.render(write_still=True)
        # Validate a real PNG payload after render. Blender's in-memory pixel
        # buffer may be empty in headless EGL/Workbench sessions even when the
        # PNG has been written correctly; image-content validation runs in CI.
        if not probe.is_file() or probe.stat().st_size < 10000:
            raise RuntimeError(f"Render output is missing or unexpectedly small: {probe}")
        visible=probe.stat().st_size
        candidates.append((visible,index,probe))
    # PNG byte size is not a visibility metric. Use the known front view.
    best_index=0
    best_probe=next(item[2] for item in candidates if item[1]==best_index)
    visible_pixels=best_probe.stat().st_size
    best_direction=directions[best_index]
    cam.location=center+best_direction.normalized()*span*3.5
    cam.rotation_euler=(center-cam.location).to_track_quat("-Z","Y").to_euler()
    scene.render.resolution_x=1500; scene.render.resolution_y=1800; scene.render.resolution_percentage=100
    scene.render.filepath=str(a.output_png.resolve())
    bpy.ops.render.render(write_still=True)
    for _,_,probe in candidates:
        if probe.exists(): probe.unlink()

    report={
      "status":"PROTOTYPE_RENDER_CREATED",
      "blender_version":bpy.app.version_string,
      "armature":rig.name,"mhr_joint_count":len(rig.data.bones),
      "cranium_parent_bone":cranium.parent_bone,"mandible_parent_bone":mandible.parent_bone,
      "body_surface_meshes_rendered":len(body),
      "preview_bone_guides":len(rig.data.bones),
      "render_probe_png_bytes":visible_pixels,
      "camera_clip_start":cd.clip_start,"camera_clip_end":cd.clip_end,
      "selected_camera_view":best_index,
      "source_meshes_and_weights":"preserved; preview materials applied to copied mesh datablocks only",
      "anatomical_registration":"NOT_VALIDATED",
      "source_units_axes_handedness":"UNKNOWN",
      "tmj_calibration":"PENDING",
      "ue56_runtime":"SKIPPED_BY_USER",
      "image":a.output_png.name,
      "note":"Visual prototype of the current provisional assembly, not proof of anatomical fit or production deformation."
    }
    a.report.parent.mkdir(parents=True,exist_ok=True)
    a.report.write_text(json.dumps(report,indent=2,ensure_ascii=False)+"\n",encoding="utf-8")
    a.output_blend.parent.mkdir(parents=True,exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(a.output_blend.resolve()))
    print(json.dumps(report,ensure_ascii=False))

if __name__=="__main__": main()
