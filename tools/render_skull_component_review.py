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
        palette.append({"component_id": index + 1, "faces": len(faces), "material": material.name, "rgb": [round(float(channel), 4) for channel in rgb]})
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
    # Keep the six anatomical views free of numeric overlays. Component IDs
    # are shown in a separate color-keyed legend to avoid obscuring anatomy.
    for name, direction in views.items():
        camera.location = target + direction * radius * 3.5
        camera.rotation_euler = (target - camera.location).to_track_quat("-Z", "Y").to_euler()
        rotation = camera.rotation_euler.to_quaternion()
        camera_right = rotation @ Vector((1, 0, 0))
        camera_up = rotation @ Vector((0, 1, 0))
        projected_x = [(point - target).dot(camera_right) for point in points]
        projected_y = [(point - target).dot(camera_up) for point in points]
        projected_width = max(projected_x) - min(projected_x)
        projected_height = max(projected_y) - min(projected_y)
        camera_data.ortho_scale = max(projected_width, projected_height, 1e-3) * 1.28

        # Softer, lower-energy lighting prevents pale surfaces from clipping to white.
        light_obj.location = target + direction * radius * 2.0 + Vector((radius, -radius, radius))
        light_obj.rotation_euler = (target - light_obj.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = str((args.output_dir / (name + ".png")).resolve())
        bpy.ops.render.render(write_still=True)
    manifest = {
        "input": args.input.name,
        "views": [name + ".png" for name in views],
        "legend_image": "component-legend.png",
        "component_count": len(groups),
        "components": palette,
        "policy": "Diagnostic visualization only. No geometry, topology, transforms, weights, or source assets are modified.",
    }
    manifest["legend"] = [
        {
            "component_id": item["component_id"],
            "face_count": item["faces"],
            "material": item["material"],
            "label_policy": "no numeric overlay on anatomy; see component-legend.png",
        }
        for item in palette
    ]
    # Render a high-contrast, two-column legend on an explicit white world background.
    world = scene.world
    world.use_nodes = True
    world_nodes = world.node_tree.nodes
    world_background = world_nodes.get("Background")
    if world_background is None:
        world_background = world_nodes.new("ShaderNodeBackground")
    world_background.inputs["Color"].default_value = (1.0, 1.0, 1.0, 1.0)
    world_background.inputs["Strength"].default_value = 1.0
    world_output = world_nodes.get("World Output")
    if world_output is None:
        world_output = world_nodes.new("ShaderNodeOutputWorld")
    if not world_output.inputs["Surface"].is_linked:
        world.node_tree.links.new(world_background.outputs["Background"], world_output.inputs["Surface"])

    legend_collection = bpy.data.collections.new("Review_Component_Legend")
    scene.collection.children.link(legend_collection)

    def emission_material(name, color):
        material = bpy.data.materials.new(name)
        material.use_nodes = True
        nodes = material.node_tree.nodes
        nodes.clear()
        emission = nodes.new("ShaderNodeEmission")
        emission.inputs["Color"].default_value = (*color[:3], 1.0)
        output = nodes.new("ShaderNodeOutputMaterial")
        material.node_tree.links.new(emission.outputs["Emission"], output.inputs["Surface"])
        return material

    text_material = emission_material("Legend_Text_Black", (0.015, 0.015, 0.015))
    add_legend_text = None

    def add_legend_text(body, x, y, size):
        text_curve = bpy.data.curves.new("LegendText", type="FONT")
        text_curve.body = body
        text_curve.size = size
        text_obj = bpy.data.objects.new("LegendText", text_curve)
        legend_collection.objects.link(text_obj)
        text_obj.location = (x, y, 0.0)
        text_obj.data.materials.append(text_material)

    def add_swatch(item, x, y):
        rgb = item.get("rgb", [0.5, 0.5, 0.5])
        swatch_material = emission_material(
            "Legend_Swatch_%03d" % item["component_id"], tuple(rgb)
        )
        mesh = bpy.data.meshes.new("LegendSwatchMesh_%03d" % item["component_id"])
        mesh.from_pydata(
            [(x, y, 0), (x + 0.28, y, 0),
             (x + 0.28, y + 0.22, 0), (x, y + 0.22, 0)],
            [], [(0, 1, 2, 3)]
        )
        mesh.materials.append(swatch_material)
        swatch_obj = bpy.data.objects.new("LegendSwatch_%03d" % item["component_id"], mesh)
        legend_collection.objects.link(swatch_obj)

    add_legend_text("SKULL COMPONENT LEGEND", -4.55, 6.45, 0.34)
    add_legend_text(
        "Color identifies a disconnected mesh component; face count is a topology measure, not a bone count.",
        -4.55, 5.95, 0.15
    )
    column_count = 2
    rows_per_column = (len(palette) + column_count - 1) // column_count
    column_x = (-4.55, 0.15)
    row_pitch = 0.48
    for index, item in enumerate(palette):
        column = index // rows_per_column
        row = index % rows_per_column
        x = column_x[column]
        y = 5.25 - row * row_pitch
        add_swatch(item, x, y - 0.04)
        add_legend_text(
            "%03d  |  %s  |  %d faces" % (
                item["component_id"], item["material"], item["faces"]
            ),
            x + 0.40, y, 0.145
        )

    camera.location = (0.0, 0.0, 20.0)
    camera.rotation_euler = (0.0, 0.0, 0.0)
    camera_data.ortho_scale = 10.0
    # Hide anatomy meshes during the legend pass so they cannot cover text or swatches.
    for obj in meshes:
        obj.hide_render = True
    scene.render.resolution_x = 1200
    scene.render.resolution_y = 1600
    scene.render.resolution_percentage = 100
    scene.render.filepath = str((args.output_dir / "component-legend.png").resolve())
    bpy.ops.render.render(write_still=True)

    (args.output_dir / "component-review-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    legend_lines = ["SKULL COMPONENT LEGEND", "IDs correspond to colored disconnected mesh components."]
    legend_lines.extend(
        "%03d | %d faces | %s" % (item["component_id"], item["faces"], item["material"])
        for item in palette
    )
    (args.output_dir / "component-legend.txt").write_text("\n".join(legend_lines) + "\n", encoding="utf-8")
    print(json.dumps({"rendered_views": list(views), "component_count": len(groups), "leader_lines": 0}))

if __name__ == "__main__":
    main()
