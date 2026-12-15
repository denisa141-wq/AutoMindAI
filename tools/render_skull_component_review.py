"""Render a non-destructive six-view component review sheet for the skull reference GLB."""
import argparse
import json
import math
import sys
from pathlib import Path

def component_groups(obj, tolerance=1e-6):
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.faces.ensure_lookup_table()
    bm.faces.index_update()
    edge_faces = {}
    def edge_key(edge):
        endpoints = []
        for vertex in edge.verts:
            point = obj.matrix_world @ vertex.co
            endpoints.append(tuple(int(round(float(point[i]) / tolerance)) for i in range(3)))
        return tuple(sorted(endpoints))
    for face in bm.faces:
        for edge in face.edges:
            edge_faces.setdefault(edge_key(edge), []).append(face)
    unseen = set(bm.faces)
    groups = []
    while unseen:
        seed = unseen.pop()
        stack, group = [seed], [seed]
        while stack:
            face = stack.pop()
            for edge in face.edges:
                endpoints = []
                for vertex in edge.verts:
                    point = obj.matrix_world @ vertex.co
                    endpoints.append(tuple(int(round(float(point[i]) / tolerance)) for i in range(3)))
                for neighbor in edge_faces.get(tuple(sorted(endpoints)), ()):
                    if neighbor in unseen:
                        unseen.remove(neighbor)
                        stack.append(neighbor)
                        group.append(neighbor)
        groups.append([face.index for face in group])
    bm.free()
    groups.sort(key=lambda g: (-len(g), min(g)))
    return groups

def main():
    import bpy
    from mathutils import Vector
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser()
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--output-dir", type=Path, required=True)
    args = parser.parse_args(argv)
    args.output_dir.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.gltf(filepath=str(args.input.resolve()))
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    skulls = [o for o in meshes if "skull" in o.name.casefold()]
    if len(skulls) != 1:
        raise RuntimeError("Expected exactly one skull mesh, found: " + repr([o.name for o in skulls]))
    skull = skulls[0]
    groups = component_groups(skull)
    palette = []
    for index, faces in enumerate(groups):
        material = bpy.data.materials.new("Component_%03d_%s" % (index + 1, "major" if len(faces) >= 1000 else "minor"))
        hue = (index * 0.618033988749895) % 1.0
        import colorsys
        rgb = colorsys.hsv_to_rgb(hue, 0.72, 0.92)
        material.diffuse_color = (*rgb, 1.0)
        material.use_nodes = True
        bsdf = material.node_tree.nodes.get("Principled BSDF")
        if bsdf:
            bsdf.inputs["Base Color"].default_value = (*rgb, 1.0)
            bsdf.inputs["Roughness"].default_value = 0.9
            if "Specular IOR Level" in bsdf.inputs:
                bsdf.inputs["Specular IOR Level"].default_value = 0.12
        skull.data.materials.append(material)
        palette.append({"component_id": index + 1, "faces": len(faces), "material": material.name})
        for face_index in faces:
            skull.data.polygons[face_index].material_index = index
    # Keep the mandible visible as a neutral contrasting object, not included in skull island counts.
    for obj in meshes:
        if obj != skull:
            mat = bpy.data.materials.new("Mandible_Neutral")
            mat.diffuse_color = (0.32, 0.36, 0.42, 1.0)
            obj.data.materials.clear()
            obj.data.materials.append(mat)
    bpy.context.scene.render.engine = "BLENDER_EEVEE_NEXT"
    scene = bpy.context.scene
    scene.render.resolution_x = 1400
    scene.render.resolution_y = 1400
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.film_transparent = False
    scene.render.image_settings.color_mode = "RGBA"
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.look = "Medium High Contrast"
    scene.view_settings.exposure = -1.25
    scene.world.color = (0.055, 0.055, 0.055)
    # Use broad frontal lighting for topology inspection.
    light_data = bpy.data.lights.new("Review_Key", "AREA")
    light_data.energy = 65
    light_data.shape = "DISK"
    light_data.size = 7
    light_obj = bpy.data.objects.new("Review_Key", light_data)
    scene.collection.objects.link(light_obj)
    points = [obj.matrix_world @ Vector(corner) for obj in meshes for corner in obj.bound_box]
    minimum = Vector(tuple(min(p[i] for p in points) for i in range(3)))
    maximum = Vector(tuple(max(p[i] for p in points) for i in range(3)))
    target = (minimum + maximum) * 0.5
    radius = max((maximum - minimum).length * 0.65, 0.5)
    camera_data = bpy.data.cameras.new("ComponentReviewCamera")
    camera = bpy.data.objects.new("ComponentReviewCamera", camera_data)
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera_data.type = "ORTHO"
    camera_data.ortho_scale = radius * 2.25  # Recomputed per view from projected mesh bounds below.
    views = {
        "front": Vector((0, -1, 0)),
        "back": Vector((0, 1, 0)),
        "left": Vector((-1, 0, 0)),
        "right": Vector((1, 0, 0)),
        "top": Vector((0, 0, 1)),
        "bottom": Vector((0, 0, -1)),
    }
    # Camera-facing numeric overlays; source geometry remains untouched.
    component_centroids = []
    for component_id, face_indices in enumerate(groups, start=1):
        vertex_ids = {vertex_index for face_index in face_indices for vertex_index in skull.data.polygons[face_index].vertices}
        world_points = [skull.matrix_world @ skull.data.vertices[index].co for index in vertex_ids]
        centroid = sum(world_points, Vector((0.0, 0.0, 0.0))) / max(len(world_points), 1)
        component_centroids.append({"component_id": component_id, "centroid": centroid})
    label_collection = bpy.data.collections.new("Review_Labels_Overlay")
    scene.collection.children.link(label_collection)
    label_material = bpy.data.materials.new("Review_Label_White")
    label_material.use_nodes = True
    nodes = label_material.node_tree.nodes
    nodes.clear()
    emission = nodes.new("ShaderNodeEmission")
    emission.inputs["Color"].default_value = (1.0, 1.0, 1.0, 1.0)
    output = nodes.new("ShaderNodeOutputMaterial")
    label_material.node_tree.links.new(emission.outputs["Emission"], output.inputs["Surface"])
    views = {
        "front": Vector((0, -1, 0)),
        "back": Vector((0, 1, 0)),
        "left": Vector((-1, 0, 0)),
        "right": Vector((1, 0, 0)),
        "top": Vector((0, 0, 1)),
        "bottom": Vector((0, 0, -1)),
    }
    for name, direction in views.items():
        for obj in list(label_collection.objects):
            bpy.data.objects.remove(obj, do_unlink=True)
        camera.location = target + direction * radius * 3.5
        camera.rotation_euler = (target - camera.location).to_track_quat("-Z", "Y").to_euler()
        # Fit the orthographic camera to the actual projected bounds for each view.
        # A single 3D bounding-box diagonal wastes most of the image area.
        rotation = camera.rotation_euler.to_quaternion()
        camera_right = rotation @ Vector((1, 0, 0))
        camera_up = rotation @ Vector((0, 1, 0))
        projected_x = [(point - target).dot(camera_right) for point in points]
        projected_y = [(point - target).dot(camera_up) for point in points]
        projected_width = max(projected_x) - min(projected_x)
        projected_height = max(projected_y) - min(projected_y)
        camera_data.ortho_scale = max(projected_width, projected_height, 1e-3) * 1.28

        # Put numeric IDs on a camera-facing plane in front of the model.
        label_plane = target + direction * radius * 2.4
        label_size = max(camera_data.ortho_scale * 0.018, 0.007)
        min_gap = label_size * 1.65
        # Keep each ID close to its own projected component centroid. Long
        # perimeter callouts made the six-view sheet unreadable because their
        # leader lines crossed the skull and one another. A deterministic local
        # spiral search resolves label collisions without sending labels across
        # the frame; short leaders are drawn only for labels that need moving.
        frame_limit = camera_data.ortho_scale * 0.47
        placed = []
        golden_angle = math.pi * (3.0 - math.sqrt(5.0))
        ordered = sorted(
            component_centroids,
            key=lambda item: (
                (item["centroid"] - target).dot(camera_up),
                (item["centroid"] - target).dot(camera_right),
                item["component_id"],
            ),
        )
        for item in ordered:
            offset = item["centroid"] - target
            desired_x = offset.dot(camera_right)
            desired_y = offset.dot(camera_up)
            chosen = None
            # Search progressively larger local rings. Clamp to the camera frame
            # and reject occupied slots; tie-breaking is deterministic.
            max_radius = camera_data.ortho_scale * 0.19
            for attempt in range(2400):
                if attempt == 0:
                    px, py = desired_x, desired_y
                else:
                    ring = min(max_radius, math.sqrt(attempt) * label_size * 0.9)
                    angle = attempt * golden_angle
                    px = desired_x + math.cos(angle) * ring
                    py = desired_y + math.sin(angle) * ring
                px = max(-frame_limit, min(frame_limit, px))
                py = max(-frame_limit, min(frame_limit, py))
                if all((px - qx) ** 2 + (py - qy) ** 2 >= min_gap ** 2 for qx, qy in placed):
                    chosen = (px, py)
                    break
            if chosen is None:
                # The dense fallback remains local and does not create a long
                # cross-skull leader. A small ID offset is preferable to a web
                # of ambiguous callout lines.
                chosen = (
                    max(-frame_limit, min(frame_limit, desired_x)),
                    max(-frame_limit, min(frame_limit, desired_y)),
                )
            placed.append(chosen)

            start = label_plane + camera_right * desired_x + camera_up * desired_y
            end = label_plane + camera_right * chosen[0] + camera_up * chosen[1]
            if (end - start).length > label_size * 0.75:
                line_curve = bpy.data.curves.new("ComponentLeader_%03d" % item["component_id"], type="CURVE")
                line_curve.dimensions = "3D"
                line_curve.resolution_u = 1
                line_curve.bevel_depth = label_size * 0.035
                line_curve.bevel_resolution = 0
                spline = line_curve.splines.new("POLY")
                spline.points.add(1)
                spline.points[0].co = (*start, 1.0)
                spline.points[1].co = (*end, 1.0)
                line_obj = bpy.data.objects.new("ComponentLeader_%03d" % item["component_id"], line_curve)
                label_collection.objects.link(line_obj)
                line_obj.data.materials.append(label_material)

            curve = bpy.data.curves.new("ComponentID_%03d" % item["component_id"], type="FONT")
            curve.body = str(item["component_id"])
            curve.size = label_size
            curve.align_x = "CENTER"
            curve.align_y = "CENTER"
            text_obj = bpy.data.objects.new("ComponentID_%03d" % item["component_id"], curve)
            label_collection.objects.link(text_obj)
            text_obj.location = label_plane + camera_right * chosen[0] + camera_up * chosen[1]
            text_obj.rotation_euler = camera.rotation_euler
            text_obj.data.materials.append(label_material)

        # Softer, lower-energy lighting prevents pale surfaces from clipping to white.
        light_obj.location = target + direction * radius * 2.0 + Vector((radius, -radius, radius))
        light_obj.rotation_euler = (target - light_obj.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = str((args.output_dir / (name + ".png")).resolve())
        bpy.ops.render.render(write_still=True)
    manifest = {
        "input": args.input.name,
        "views": [name + ".png" for name in views],
        "component_count": len(groups),
        "components": palette,
        "policy": "Diagnostic visualization only. No geometry, topology, transforms, weights, or source assets are modified.",
    }
    (args.output_dir / "component-review-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"rendered_views": list(views), "component_count": len(groups)}))

if __name__ == "__main__":
    main()
