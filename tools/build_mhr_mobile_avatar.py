#!/usr/bin/env python3
"""Build a mobile MHR GLB with the existing MHR face and calibrated eye overlays.

This is a non-destructive derivative: the source FBX is read-only. The main
body/head mesh, MHR armature, skin weights and native shape keys are retained.
Two eye assemblies (sclera, limbal ring, grey-blue iris and pupil) are added
to the existing l_eye/r_eye bones using dimensions derived from the existing
AutoMindAI QML eye proxy and MHR eye-bone landmarks.

This deliberately does not fabricate teeth, tongue, hair, textures, animation
clips, or semantic morph remapping. The nose, eyelids, lips and ears are
already sculpted into the continuous MHR body mesh.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Vector


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def remove_exact_duplicate_shape_keys(mesh):
    keys = mesh.data.shape_keys
    if not keys:
        raise RuntimeError("The source body mesh has no shape keys")
    blocks = keys.key_blocks
    removed = []
    for key in list(blocks)[1:]:
        if not key.name.endswith(".001"):
            continue
        base_name = key.name[:-4]
        base = blocks.get(base_name)
        if base is None or len(base.data) != len(key.data):
            raise RuntimeError(f"Cannot verify duplicate shape key {key.name}")
        max_delta = max(
            ((a.co - b.co).length for a, b in zip(base.data, key.data)),
            default=0.0,
        )
        if max_delta > 1e-8:
            raise RuntimeError(
                f"Shape key {key.name} differs from {base_name}: max delta {max_delta}"
            )
        mesh.shape_key_remove(key)
        removed.append({"name": key.name, "duplicate_of": base_name, "max_delta": max_delta})
    names = [block.name for block in mesh.data.shape_keys.key_blocks if block.name != "Basis"]
    expected = [f"shape_{index}" for index in range(117)]
    if names != expected:
        raise RuntimeError("The source body must retain native MHR shape_0..shape_116")
    return removed, names


def make_material(name, color, roughness, metallic=0.0):
    material = bpy.data.materials.new(name=name)
    material.diffuse_color = (*color, 1.0)
    material.use_nodes = True
    principled = material.node_tree.nodes.get("Principled BSDF")
    if principled:
        principled.inputs["Base Color"].default_value = (*color, 1.0)
        principled.inputs["Roughness"].default_value = roughness
        principled.inputs["Metallic"].default_value = metallic
    return material


def append_uv_sphere(vertices, faces, materials, face_materials, vertex_groups,
                     center, radii, material_index, group_name,
                     segments=32, rings=20):
    """Append a smooth ellipsoid in MHR armature-local centimetre units.

    MHR's local axes are X lateral, Y vertical and +Z anterior (face-forward).
    """
    center = Vector(center)
    rx, ry, rz = radii
    base = len(vertices)
    for ring in range(rings + 1):
        theta = math.pi * ring / rings
        sin_t = math.sin(theta)
        cos_t = math.cos(theta)
        for segment in range(segments):
            phi = 2.0 * math.pi * segment / segments
            x = center.x + rx * sin_t * math.cos(phi)
            y = center.y + ry * cos_t
            z = center.z + rz * sin_t * math.sin(phi)
            vertices.append((x, y, z))
            vertex_groups.append(group_name)
    for ring in range(rings):
        for segment in range(segments):
            a = base + ring * segments + segment
            b = base + ring * segments + (segment + 1) % segments
            c = base + (ring + 1) * segments + (segment + 1) % segments
            d = base + (ring + 1) * segments + segment
            faces.append((a, b, c, d))
            face_materials.append(material_index)
    materials.append({
        "group": group_name,
        "start": base,
        "end": len(vertices),
        "component": material_index,
    })


def add_eye_assemblies(rig):
    material_list = [
        make_material("AutoMindAI_Eye_Sclera", (0.91, 0.91, 0.88), 0.28),
        make_material("AutoMindAI_Eye_LimbalRing", (0.16, 0.24, 0.31), 0.32),
        make_material("AutoMindAI_Eye_Iris_GreyBlue", (0.561, 0.686, 0.769), 0.24),
        make_material("AutoMindAI_Eye_Pupil", (0.012, 0.018, 0.026), 0.18),
        make_material("AutoMindAI_Eye_CornealHighlight", (0.96, 0.98, 1.0), 0.08),
    ]
    vertices, faces, component_ranges, face_materials, group_for_vertex = [], [], [], [], []
    eye_reports = []
    for side in ("l", "r"):
        bone_name = f"{side}_eye"
        bone = rig.data.bones.get(bone_name)
        if bone is None:
            raise RuntimeError(f"Required MHR eye bone is missing: {bone_name}")
        center = bone.head_local.copy()

        # The QML prototype establishes separate sclera/iris/pupil geometry and
        # the identity profile fixes the iris to grey-blue (#8FAFC4). Scale is
        # now expressed relative to the actual MHR eye-bone pivot, not the old
        # procedural head's origin.
        components = [
            # Eye pivot to front skin surface is 1.54 cm (measured by a
            # BVH ray against the original LOD3 mesh). The sclera is moved
            # forward so its anterior cap clears the sculpted eye opening.
            ("sclera", (1.30, 0.90, 0.86), (0.0, 0.0, 1.18), 0),
            ("limbal_ring", (0.56, 0.56, 0.105), (0.0, 0.0, 2.04), 1),
            ("iris", (0.49, 0.49, 0.12), (0.0, 0.0, 2.05), 2),
            ("pupil", (0.17, 0.19, 0.075), (0.0, 0.0, 2.15), 3),
            ("catchlight", (0.075, 0.10, 0.045), (-0.15, 0.17, 2.20), 4),
        ]
        for component_name, radii, offset, material_index in components:
            local_center = center + Vector(offset)
            start = len(vertices)
            append_uv_sphere(
                vertices, faces, component_ranges, face_materials, group_for_vertex,
                local_center, radii, material_index, bone_name,
            )
            end = len(vertices)
            eye_reports.append({
                "side": side,
                "bone": bone_name,
                "component": component_name,
                "vertex_start": start,
                "vertex_end": end,
                "material": material_list[material_index].name,
                "center_armature_local": [round(float(v), 6) for v in local_center],
                "radii_armature_local": list(radii),
            })

    mesh_data = bpy.data.meshes.new("AutoMindAI_MHR_Eye_Assemblies")
    mesh_data.from_pydata(vertices, [], faces)
    mesh_data.update()
    eye_obj = bpy.data.objects.new("AutoMindAI_MHR_Eye_Assemblies", mesh_data)
    bpy.context.collection.objects.link(eye_obj)

    for material in material_list:
        mesh_data.materials.append(material)
    for polygon, material_index in zip(mesh_data.polygons, face_materials):
        polygon.material_index = material_index
        polygon.use_smooth = True

    for side in ("l", "r"):
        group_name = f"{side}_eye"
        group = eye_obj.vertex_groups.new(name=group_name)
        indices = [i for i, assigned in enumerate(group_for_vertex) if assigned == group_name]
        group.add(indices, 1.0, "REPLACE")

    # Match the imported body's hierarchy exactly: the source MHR mesh is a
    # child of body_world with identity local transform. Keeping this eye mesh
    # under the same armature root is required for glTF to inherit the scene
    # scale / Y-up rotation rather than exporting a detached top-level node.
    eye_obj.parent = rig
    eye_obj.matrix_parent_inverse.identity()
    eye_obj.matrix_basis.identity()
    armature_modifier = eye_obj.modifiers.new("MHR_EyeBoneAttachment", "ARMATURE")
    armature_modifier.object = rig
    armature_modifier.use_vertex_groups = True
    armature_modifier.use_bone_envelopes = False

    return eye_obj, eye_reports


def render_review(mesh, rig, eye_obj, output_path: Path):
    """Write quick front/back inspection renders for the MHR eye placement."""
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE_NEXT"
    scene.render.resolution_x = 768
    scene.render.resolution_y = 768
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.film_transparent = False
    scene.render.resolution_percentage = 100
    scene.world.color = (0.035, 0.035, 0.035)
    if hasattr(scene, "eevee"):
        scene.eevee.taa_render_samples = 8

    if not mesh.data.materials:
        mesh.data.materials.append(
            make_material("AutoMindAI_MHR_Preview_Skin", (0.64, 0.47, 0.42), 0.62)
        )

    target = Vector((0.0, 0.0, 1.63))
    bpy.ops.object.camera_add(location=(0.0, -1.60, 1.63))
    camera = bpy.context.object
    camera.name = "MHR_EyeReview_Camera"
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = 0.24
    scene.camera = camera

    lights = []
    for location, energy, size in [
        ((-0.45, -0.9, 2.0), 520, 0.8),
        ((0.55, -0.65, 1.75), 90, 0.7),
    ]:
        bpy.ops.object.light_add(type="AREA", location=location)
        light = bpy.context.object
        light.data.energy = energy
        light.data.shape = "DISK"
        light.data.size = size
        lights.append(light)

    images = []
    for view_name, camera_y in (("from_minus_y", -1.60), ("from_plus_y", 1.60)):
        camera.location = (0.0, camera_y, 1.63)
        camera.rotation_euler = (target - camera.location).to_track_quat("-Z", "Y").to_euler()
        for light, (x, y, z) in zip(lights, [(-0.45, camera_y * 0.6, 2.0), (0.55, camera_y * 0.4, 1.75)]):
            light.location = (x, y, z)
            light.rotation_euler = (target - light.location).to_track_quat("-Z", "Y").to_euler()
        image_path = output_path.with_name(f"{output_path.stem}_{view_name}.png")
        scene.render.filepath = str(image_path)
        bpy.ops.render.render(write_still=True)
        images.append(str(image_path))
    return images


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--review-render", type=Path)
    args = parser.parse_args(argv)
    if not bpy.app.background:
        raise RuntimeError("Run Blender with --background --factory-startup.")
    try:
        import numpy  # noqa: F401
    except ImportError as exc:
        raise RuntimeError("Blender glTF export requires numpy in this Blender Python.") from exc

    source = args.fbx.resolve(strict=True)
    output = args.out.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    source_hash = sha256(source)

    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.fbx(filepath=str(source), use_anim=False)

    meshes = [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]
    rigs = [obj for obj in bpy.context.scene.objects if obj.type == "ARMATURE"]
    if len(meshes) != 1 or len(rigs) != 1:
        raise RuntimeError(f"Expected 1 body mesh and 1 armature; found {len(meshes)} / {len(rigs)}")
    body, rig = meshes[0], rigs[0]
    if not any(mod.type == "ARMATURE" and mod.object == rig for mod in body.modifiers):
        raise RuntimeError("The source MHR body mesh is not bound to the imported armature")
    if len(rig.data.bones) != 126:
        raise RuntimeError(f"Expected 126 MHR bones, got {len(rig.data.bones)}")

    removed, morph_names = remove_exact_duplicate_shape_keys(body)
    if len(morph_names) != 117:
        raise RuntimeError(f"Expected 117 MHR shape keys, got {len(morph_names)}")

    if len(body.data.materials) == 0:
        skin = make_material("AutoMindAI_MHR_Preview_NeutralSkin", (0.64, 0.47, 0.42), 0.62)
        body.data.materials.append(skin)

    eyes, eye_report = add_eye_assemblies(rig)

    review_images = render_review(body, rig, eyes, args.review_render.resolve()) if args.review_render else []

    bpy.ops.object.select_all(action="DESELECT")
    for obj in (rig, body, eyes):
        obj.select_set(True)
    bpy.context.view_layer.objects.active = body

    result = bpy.ops.export_scene.gltf(
        filepath=str(output),
        export_format="GLB",
        use_selection=True,
        export_yup=True,
        export_apply=False,
        export_skins=True,
        export_all_influences=True,
        export_morph=True,
        export_animations=False,
        export_materials="EXPORT",
        export_extras=True,
    )
    if "FINISHED" not in result or not output.is_file() or output.stat().st_size <= 0:
        raise RuntimeError(f"glTF export failed: {result}")

    repo_root = Path(__file__).resolve().parents[1]
    def report_path(value: Path) -> str:
        try:
            return value.relative_to(repo_root).as_posix()
        except ValueError:
            return value.name

    report = {
        "schema_version": 1,
        "status": "MOBILE_MHR_WITH_EYE_ASSEMBLIES_EXPORTED",
        "source_fbx": report_path(source),
        "source_fbx_sha256": source_hash,
        "output_glb": report_path(output),
        "output_glb_sha256": sha256(output),
        "output_bytes": output.stat().st_size,
        "blender_version": bpy.app.version_string,
        "body_mesh_name": body.name,
        "body_mesh_vertex_count": len(body.data.vertices),
        "body_mesh_polygon_count": len(body.data.polygons),
        "bone_count": len(rig.data.bones),
        "mhr_morph_target_count": len(morph_names),
        "mhr_morph_target_names": morph_names,
        "body_mesh_source_geometry_modified": False,
        "eye_object_name": eyes.name,
        "eye_object_vertex_count": len(eyes.data.vertices),
        "eye_object_polygon_count": len(eyes.data.polygons),
        "eye_components": eye_report,
        "eye_meshes_attached_to": ["l_eye", "r_eye"],
        "eye_material_identity_color": "#8FAFC4",
        "no_animation_clips_exported": True,
        "review_renders": [Path(item).name for item in review_images],
        "limitations": [
            "The original MHR FBX body mesh is retained; no source vertices or skin weights are transferred.",
            "Nose, eyelid contours, lips, jaw and ears remain the sculpted continuous MHR body mesh.",
            "Sclera, limbal rings, grey-blue irises, pupils and catchlights are derived from AutoMindAI's existing QML eye proxy, attached to MHR l_eye/r_eye joints.",
            "Eye gaze and pupil dilation controls are not yet driven by Android runtime; eye assemblies follow their MHR joints when animated.",
            "The source MHR face/body has no separate teeth, gums, tongue or hair meshes.",
            "Materials are local preview materials, not upstream Meta textures.",
            "No facial or body animation clip is fabricated.",
            "The output needs visual review and on-device Filament verification before production approval."
        ],
    }
    output.with_suffix(".report.json").write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({k: report[k] for k in (
        "status", "output_bytes", "output_glb_sha256", "bone_count",
        "mhr_morph_target_count", "eye_object_vertex_count",
        "eye_object_polygon_count", "eye_meshes_attached_to",
        "body_mesh_source_geometry_modified", "review_renders"
    )}, ensure_ascii=False))


if __name__ == "__main__":
    main()
