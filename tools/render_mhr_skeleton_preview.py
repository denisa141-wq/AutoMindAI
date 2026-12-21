"""Render a PNG preview of the official Meta MHR LOD0 armature in Blender."""
import argparse
import json
import sys
from pathlib import Path

import bpy
from mathutils import Vector


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser()
    parser.add_argument("--assets", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args(argv)
    args.out.mkdir(parents=True, exist_ok=True)

    source = args.assets / "lod0.fbx"
    if not source.is_file():
        raise FileNotFoundError(source)

    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.fbx(filepath=str(source.resolve()), use_anim=False)

    armatures = [obj for obj in bpy.context.scene.objects if obj.type == "ARMATURE"]
    if len(armatures) != 1:
        raise RuntimeError(f"Expected exactly one armature, found {len(armatures)}")

    arm = armatures[0]
    # Keep the imported source mesh in the inspection scene, but hide it from
    # the render so the bone-coordinate proxy rig is not occluded by the body.
    source_meshes = [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]
    for mesh in source_meshes:
        mesh.hide_render = True
    bones = list(arm.data.bones)
    if not bones:
        raise RuntimeError("Imported armature has no bones")

    points = []
    for bone in bones:
        points.extend((arm.matrix_world @ bone.head_local, arm.matrix_world @ bone.tail_local))
    low = Vector(tuple(min(p[i] for p in points) for i in range(3)))
    high = Vector(tuple(max(p[i] for p in points) for i in range(3)))
    center = (low + high) * 0.5
    span = max(high.x-low.x, high.y-low.y, high.z-low.z, 0.1)
    radius = span * 0.006
    joint_radius = span * 0.0045

    def make_mat(name, color):
        mat = bpy.data.materials.new(name)
        mat.diffuse_color = (*color, 1)
        mat.use_nodes = True
        mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (*color, 1)
        mat.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.55
        return mat

    bone_mat = make_mat("MHR_Bone_Cyan", (0.08, 0.55, 0.72))
    joint_mat = make_mat("MHR_Joint_Amber", (0.95, 0.48, 0.08))
    collection = bpy.data.collections.new("MHR_RENDER_PREVIEW_ONLY")
    bpy.context.scene.collection.children.link(collection)

    def move_to_preview(obj):
        for coll in list(obj.users_collection):
            coll.objects.unlink(obj)
        collection.objects.link(obj)

    for bone in bones:
        head = arm.matrix_world @ bone.head_local
        tail = arm.matrix_world @ bone.tail_local
        delta = tail - head
        if delta.length > 1e-6:
            bpy.ops.mesh.primitive_cylinder_add(vertices=12, radius=radius, depth=delta.length, location=(head+tail)*0.5)
            rod = bpy.context.object
            rod.name = "PREVIEW_BONE_" + bone.name
            rod.rotation_euler = delta.to_track_quat("Z", "Y").to_euler()
            rod.data.materials.append(bone_mat)
            move_to_preview(rod)
        bpy.ops.mesh.primitive_uv_sphere_add(segments=10, ring_count=6, radius=joint_radius, location=head)
        joint = bpy.context.object
        joint.name = "PREVIEW_JOINT_HEAD_" + bone.name
        joint.data.materials.append(joint_mat)
        move_to_preview(joint)

        bpy.ops.mesh.primitive_uv_sphere_add(
            segments=10, ring_count=6, radius=joint_radius, location=tail
        )
        tail_joint = bpy.context.object
        tail_joint.name = "PREVIEW_JOINT_TAIL_" + bone.name
        tail_joint.data.materials.append(joint_mat)
        move_to_preview(tail_joint)

    scene = bpy.context.scene
    # Blender 5.x exposes the Eevee engine as BLENDER_EEVEE; the old
    # BLENDER_EEVEE_NEXT identifier was removed and makes headless renders fail.
    available_engines = {item.identifier for item in scene.render.bl_rna.properties["engine"].enum_items}
    if "BLENDER_EEVEE" in available_engines:
        scene.render.engine = "BLENDER_EEVEE"
    elif "CYCLES" in available_engines:
        scene.render.engine = "CYCLES"
    else:
        raise RuntimeError(f"No supported render engine found: {sorted(available_engines)}")
    # Keep the headless CI preview bounded: the imported MHR rig contains many
    # helper rods/joints and ten orthographic renders. Preview resolution and
    # EEVEE samples are intentionally lower than a final artist render.
    scene.render.resolution_x = 800
    scene.render.resolution_y = 1000
    scene.render.resolution_percentage = 70
    if hasattr(scene, "eevee") and hasattr(scene.eevee, "taa_render_samples"):
        scene.eevee.taa_render_samples = 8
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.film_transparent = False
    scene.view_settings.view_transform = "Standard"
    world = scene.world or bpy.data.worlds.new("MHRPreviewWorld")
    scene.world = world
    world.color = (0.025, 0.03, 0.04)

    light_data = bpy.data.lights.new("MHR_Key", "AREA")
    light = bpy.data.objects.new("MHR_Key", light_data)
    scene.collection.objects.link(light)
    light.location = center + Vector((span, -span*1.5, span*1.4))
    light_data.energy = 2200
    light_data.shape = "DISK"
    light_data.size = span

    camera_data = bpy.data.cameras.new("MHR_Preview_Camera")
    camera = bpy.data.objects.new("MHR_Preview_Camera", camera_data)
    scene.collection.objects.link(camera)
    camera.location = center + Vector((0, -span*3.2, span*0.15))
    camera.rotation_euler = (center-camera.location).to_track_quat("-Z", "Y").to_euler()
    camera_data.type = "ORTHO"
    camera_data.ortho_scale = span * 1.28
    scene.camera = camera

    # Keep the existing front preview and render four additional orthographic views.
    # Camera-only changes: imported FBX, armature, mesh and weights remain untouched.
    views = {
        "front": (Vector((0, -span * 3.2, 0.15 * span)), Vector((0, 0, 1))),
        "left": (Vector((-span * 3.2, 0, 0.15 * span)), Vector((0, 0, 1))),
        "right": (Vector((span * 3.2, 0, 0.15 * span)), Vector((0, 0, 1))),
        "top": (Vector((0, 0, span * 3.2)), Vector((0, 1, 0))),
        "bottom": (Vector((0, 0, -span * 3.2)), Vector((0, 1, 0))),
    }
    rendered_views = {}
    camera_data.type = "ORTHO"
    camera_data.ortho_scale = span * 1.28
    for view_name, (offset, up_axis) in views.items():
        camera.location = center + offset
        camera.rotation_euler = (center-camera.location).to_track_quat("-Z", "Y").to_euler()
        # For vertical views, use the body's longitudinal axis as camera up.
        if view_name in ("top", "bottom"):
            camera.rotation_euler = (center-camera.location).to_track_quat("-Z", "Y").to_euler()
        view_png = args.out / f"mhr_lod0_skeleton_{view_name}.png"
        scene.render.filepath = str(view_png)
        bpy.ops.render.render(write_still=True)
        rendered_views[view_name] = view_png.name

    bpy.ops.wm.save_as_mainfile(filepath=str(args.out / "mhr_lod0_skeleton_preview.blend"))

    # Render the actual imported head surface in close-up views for facial
    # development. This is a camera/render operation only: no mesh, rig,
    # morph target, bind-pose or weight data is edited.
    # FBX armature display shapes are separate helper objects. Hiding the
    # armature object alone does not hide those meshes from the render engine.
    # Suppress only these viewport helpers in this disposable preview scene;
    # never alter the source body mesh or its skinning data.
    armature_display_helpers = []
    for pose_bone in arm.pose.bones:
        helper = pose_bone.custom_shape
        if helper is not None:
            helper.hide_render = True
            armature_display_helpers.append(helper.name)
            # Detach the viewport-only shape from this disposable imported rig.
            # The source FBX on disk and canonical exported GLB are not modified.
            pose_bone.custom_shape = None
    arm.data.display_type = "OCTAHEDRAL"

    # The skeleton rods and joint spheres belong to the preview-only
    # collection. Hide them for the facial surface pass; otherwise they remain
    # visible even after the imported armature and helper meshes are hidden.
    for preview_object in collection.objects:
        preview_object.hide_render = True

    face_meshes = []
    face_points = []
    for mesh in source_meshes:
        # Only the true body surface participates in facial review. FBX may
        # import armature display shapes as meshes; they are not avatar skin.
        armature_modifiers = [modifier for modifier in mesh.modifiers
                              if modifier.type == "ARMATURE" and modifier.object == arm]
        if not armature_modifiers:
            mesh.hide_render = True
            continue
        group_lookup = {group.name: group.index for group in mesh.vertex_groups}
        head_indices = {
            group_lookup[name] for name in ("c_head", "c_jaw")
            if name in group_lookup
        }
        if not head_indices:
            continue
        face_vertices = []
        for vertex in mesh.data.vertices:
            if any(a.group in head_indices and a.weight > 0.05 for a in vertex.groups):
                world = mesh.matrix_world @ vertex.co
                face_vertices.append(world.copy())
        if face_vertices:
            face_meshes.append(mesh)
            face_points.extend(face_vertices)
    if not face_points:
        raise RuntimeError("No head/jaw weighted surface vertices found for facial preview")

    # FBX-authored face materials can produce a clipped white preview under
    # Blender's review lighting. Use a neutral matte override only on copied
    # mesh datablocks in this disposable render scene. The source FBX and
    # canonical GLB/material assets remain untouched.
    preview_face_mat = bpy.data.materials.new("MHR_Facial_Preview_Neutral_Matte")
    preview_face_mat.diffuse_color = (0.32, 0.36, 0.40, 1.0)
    preview_face_mat.use_nodes = True
    principled = preview_face_mat.node_tree.nodes.get("Principled BSDF")
    if principled is None:
        raise RuntimeError("Could not create Principled BSDF for facial preview material")
    principled.inputs["Base Color"].default_value = (0.32, 0.36, 0.40, 1.0)
    principled.inputs["Roughness"].default_value = 0.88
    principled.inputs["Metallic"].default_value = 0.0
    specular_input = principled.inputs.get("Specular IOR Level")
    if specular_input is None:
        specular_input = principled.inputs.get("Specular")
    if specular_input is not None:
        specular_input.default_value = 0.12
    for mesh in face_meshes:
        # Isolate material-slot edits from any shared imported mesh datablock.
        mesh.data = mesh.data.copy()
        mesh.data.materials.clear()
        mesh.data.materials.append(preview_face_mat)
    for mesh in source_meshes:
        mesh.hide_render = mesh not in face_meshes
    arm.hide_render = True
    face_low = Vector(tuple(min(p[i] for p in face_points) for i in range(3)))
    face_high = Vector(tuple(max(p[i] for p in face_points) for i in range(3)))
    face_center = (face_low + face_high) * 0.5
    face_span_x = max(face_high.x - face_low.x, 0.1)
    face_span_y = max(face_high.y - face_low.y, 0.1)
    face_span_z = max(face_high.z - face_low.z, 0.1)
    face_scale = max(face_span_x, face_span_y, face_span_z) * 1.28
    scene.render.resolution_x = 900
    scene.render.resolution_y = 900
    scene.render.resolution_percentage = 65
    scene.eevee.taa_render_samples = 8
    camera_data.type = "ORTHO"
    camera_data.ortho_scale = face_scale
    face_views = {
        "front": (Vector((0, -1, 0.08)), Vector((0, 0, 1))),
        "left": (Vector((-1, 0, 0.08)), Vector((0, 0, 1))),
        "right": (Vector((1, 0, 0.08)), Vector((0, 0, 1))),
        "three_quarter": (Vector((0.72, -0.72, 0.08)), Vector((0, 0, 1))),
        "rear": (Vector((0, 1, 0.08)), Vector((0, 0, 1))),
    }
    # The full-body skeleton preview uses a brighter key light. For facial
    # inspection, reduce exposure from the same area light and add restrained
    # world fill so the nose, philtrum, lips and brow relief remain readable.
    # This affects rendering only; no source material or mesh data is changed.
    light.location = face_center + Vector((face_span_x * 1.5, -face_span_y * 2.0, face_span_z * 1.2))
    light_data.energy = 12
    light_data.size = max(face_span_x * 1.25, 0.35)
    fill_data = bpy.data.lights.new("MHR_Facial_Fill", "AREA")
    fill_light = bpy.data.objects.new("MHR_Facial_Fill", fill_data)
    scene.collection.objects.link(fill_light)
    fill_light.location = face_center + Vector((-face_span_x * 1.4, -face_span_y * 1.4, face_span_z * 0.35))
    fill_data.energy = 4
    fill_data.shape = "DISK"
    fill_data.size = max(face_span_x * 1.5, 0.4)
    fill_light.rotation_euler = (face_center - fill_light.location).to_track_quat("-Z", "Y").to_euler()
    scene.world.use_nodes = True
    background = scene.world.node_tree.nodes.get("Background")
    if background is not None:
        background.inputs["Color"].default_value = (0.12, 0.12, 0.12, 1.0)
        background.inputs["Strength"].default_value = 0.05
    scene.view_settings.exposure = -1.0
    scene.view_settings.gamma = 1.0

    facial_views = {}
    facial_render_quality = {}
    for view_name, (direction, up_axis) in face_views.items():
        camera.location = face_center + direction.normalized() * face_scale * 2.8
        camera.rotation_euler = (face_center-camera.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = str(args.out / f"mhr_lod0_face_{view_name}.png")
        bpy.ops.render.render(write_still=True)
        image_path = args.out / f"mhr_lod0_face_{view_name}.png"
        rendered_image = bpy.data.images.load(str(image_path), check_existing=False)
        rgba = list(rendered_image.pixels)
        pixel_count = len(rgba) // 4
        clipped_pixels = sum(
            1 for index in range(0, len(rgba), 4)
            if max(rgba[index], rgba[index + 1], rgba[index + 2]) >= 0.97
        )
        clipped_ratio = clipped_pixels / max(pixel_count, 1)
        bpy.data.images.remove(rendered_image)
        if clipped_ratio > 0.20:
            raise RuntimeError(
                f"Facial preview {view_name} is overexposed: "
                f"{clipped_ratio:.1%} clipped pixels (limit 20%)"
            )
        facial_views[view_name] = f"mhr_lod0_face_{view_name}.png"
        facial_render_quality[view_name] = {
            "clipped_pixel_ratio": round(clipped_ratio, 6),
            "max_clipped_pixel_ratio": 0.20,
            "status": "PASS",
        }
    for mesh in source_meshes:
        mesh.hide_render = True
    arm.hide_render = False
    scene.render.resolution_x = 1200
    scene.render.resolution_y = 1600

    # Bone coordinates are armature-local; the imported armature object can carry
    # a non-identity scale. Use transformed world-space endpoints for all physical
    # length checks and keep local lengths only as diagnostic metadata.
    bone_lengths_local = {}
    bone_lengths_world = {}
    bone_geometry = {}
    for bone in bones:
        head_world = arm.matrix_world @ bone.head_local
        tail_world = arm.matrix_world @ bone.tail_local
        local_length = (bone.tail_local - bone.head_local).length
        world_length = (tail_world - head_world).length
        bone_lengths_local[bone.name] = round(local_length, 8)
        bone_lengths_world[bone.name] = round(world_length, 8)
        bone_geometry[bone.name] = {
            "parent": bone.parent.name if bone.parent else None,
            "connected": bool(bone.use_connect),
            "deform": bool(bone.use_deform),
            "length_armature_local_units": round(local_length, 8),
            "length_world_scene_units": round(world_length, 8),
            "head_local": [round(float(v), 8) for v in bone.head_local],
            "tail_local": [round(float(v), 8) for v in bone.tail_local],
            "head_world": [round(float(v), 8) for v in head_world],
            "tail_world": [round(float(v), 8) for v in tail_world],
        }

    # Relative threshold avoids assuming the FBX/Blender scene uses meters.
    # This flags unusually tiny segments for review; it does not declare them invalid.
    short_segment_threshold_world = span * 1e-4
    short_segment_bones = [
        name for name, length in bone_lengths_world.items()
        if length < short_segment_threshold_world
    ]
    foot_bone_review = {
        name: {
            **bone_geometry[name],
            "review_flag": (
                "SHORT_WORLDSPACE_SEGMENT_REQUIRES_SEMANTIC_REVIEW"
                if bone_lengths_world[name] < short_segment_threshold_world
                else "NO_SHORT_SEGMENT_FLAG"
            ),
        }
        for name in ("l_foot", "r_foot") if name in bone_geometry
    }
    report = {
        "source": "official Meta MHR v1.0.1 lod0.fbx",
        "blender_version": bpy.app.version_string,
        "armature": arm.name,
        "bone_count": len(bones),
        "bone_length_min_world_scene_units": min(bone_lengths_world.values()),
        "bone_length_max_world_scene_units": max(bone_lengths_world.values()),
        "bone_length_min_armature_local_units": min(bone_lengths_local.values()),
        "bone_length_max_armature_local_units": max(bone_lengths_local.values()),
        "zero_or_near_zero_length_bones_world": [
            name for name, length in bone_lengths_world.items() if length <= 1e-8
        ],
        "short_segment_threshold_world_scene_units": short_segment_threshold_world,
        "short_segment_bones_world": short_segment_bones,
        "bone_lengths_armature_local_units": bone_lengths_local,
        "bone_lengths_world_scene_units": bone_lengths_world,
        "bone_geometry": bone_geometry,
        "foot_bone_review": foot_bone_review,
        "png": rendered_views["front"],
        "rendered_views": rendered_views,
        "facial_surface_views": facial_views,
        "facial_render_quality": facial_render_quality,
        "facial_surface_meshes": [mesh.name for mesh in face_meshes],
        "hidden_armature_display_helpers": sorted(set(armature_display_helpers)),
        "facial_surface_bounds_world": {"min": [round(float(v), 6) for v in face_low], "max": [round(float(v), 6) for v in face_high]},
        "source_meshes_hidden_from_render": len(source_meshes),
        "note": "PNG renders proxy rods/spheres at imported bone head/tail coordinates; imported source meshes are hidden from render to prevent occlusion. Physical segment lengths are calculated from world-space endpoints after the armature object transform; local lengths are reported separately. Short-segment flags are relative review prompts, not anatomical failure verdicts. Original armature and source FBX are not modified. This is not a skin-deformation validation."
    }
    (args.out / "mhr_skeleton_preview_report.json").write_text(json.dumps(report, indent=2)+"\n", encoding="utf-8")
    print(json.dumps(report))


if __name__ == "__main__":
    main()
