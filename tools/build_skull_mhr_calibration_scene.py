"""Build a non-destructive MHR-126/skull measurement scene; never attach or edit source rigs."""
from __future__ import annotations
import argparse, hashlib, json, math, sys
from pathlib import Path
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from io_scene_fbx import import_fbx as fbx_importer, parse_fbx
JOINTS = ("c_head", "c_jaw")

# Explicitly pin every FBX importer option that can affect the armature's
# coordinate frame, scale, bone orientation, hierarchy, or rest pose.
FBX_IMPORT_SETTINGS = {
    "use_manual_orientation": False,
    "axis_forward": "-Z",
    "axis_up": "Y",
    "global_scale": 1.0,
    "bake_space_transform": False,
    "use_anim": False,
    "ignore_leaf_bones": False,
    "force_connect_children": False,
    "automatic_bone_orientation": False,
    "primary_bone_axis": "Y",
    "secondary_bone_axis": "X",
    "use_prepost_rot": True,
}


def scene_unit_settings(scene):
    units = scene.unit_settings
    return {
        "system": str(units.system),
        "scale_length": float(units.scale_length),
        "length_unit": str(units.length_unit),
        "system_rotation": str(getattr(units, "system_rotation", "UNAVAILABLE")),
    }


def fbx_embedded_global_settings(path):
    # Use the exact parser shipped with Blender's enabled FBX importer. These
    # are the same GlobalSettings values consumed by import_fbx.load().
    root, version = parse_fbx.parse(str(path))
    settings = fbx_importer.elem_find_first(root, b"GlobalSettings")
    properties = fbx_importer.elem_find_first(settings, b"Properties70") if settings else None
    if properties is None:
        raise RuntimeError("Source FBX has no GlobalSettings/Properties70 block")
    number = fbx_importer.elem_props_get_number
    integer = fbx_importer.elem_props_get_integer

    def required(getter, property_name):
        # Do not silently substitute importer defaults: this report claims to
        # describe values authored in this FBX file, not Blender fallbacks.
        value = getter(properties, property_name, None)
        if value is None:
            raise RuntimeError(
                "Source FBX GlobalSettings is missing required property %s"
                % property_name.decode("ascii")
            )
        return value

    return {
        "fbx_version": int(version),
        "unit_scale_factor": float(required(number, b"UnitScaleFactor")),
        "original_unit_scale_factor": float(required(number, b"OriginalUnitScaleFactor")),
        "front_axis": int(required(integer, b"FrontAxis")),
        "front_axis_sign": int(required(integer, b"FrontAxisSign")),
        "up_axis": int(required(integer, b"UpAxis")),
        "up_axis_sign": int(required(integer, b"UpAxisSign")),
        "coord_axis": int(required(integer, b"CoordAxis")),
        "coord_axis_sign": int(required(integer, b"CoordAxisSign")),
    }



def fbx_source_model_node_audit(path, target_names=("c_head", "c_jaw")):
    """Read authored FBX Model TRS/rotation properties and OO parent links.

    This is source provenance only. It deliberately does not calculate or apply
    a corrective transform and does not infer an anatomical hinge.
    """
    root, version = parse_fbx.parse(str(path))
    objects = fbx_importer.elem_find_first(root, b"Objects")
    connections = fbx_importer.elem_find_first(root, b"Connections")
    if objects is None or connections is None:
        raise RuntimeError("Source FBX must contain Objects and Connections sections")

    models = {}
    for model in fbx_importer.elem_find_iter(objects, b"Model"):
        if not model.props or not model.elems:
            continue
        model_id = fbx_importer.elem_uuid(model)
        name = fbx_importer.elem_name_ensure_class(model, b"Model")
        props = fbx_importer.elem_find_first(model, b"Properties70")
        vector_names = (
            b"Lcl Translation", b"Lcl Rotation", b"Lcl Scaling",
            b"PreRotation", b"PostRotation", b"RotationOffset",
            b"RotationPivot", b"ScalingOffset", b"ScalingPivot",
            b"GeometricTranslation", b"GeometricRotation", b"GeometricScaling",
        )
        vectors = {}
        for prop_name in vector_names:
            value = fbx_importer.elem_props_get_vector_3d(props, prop_name, None)
            vectors[prop_name.decode("ascii")] = (
                [float(component) for component in value] if value is not None else None
            )
        models[model_id] = {
            "id": int(model_id),
            "name": name,
            "vectors": vectors,
            "rotation_active": fbx_importer.elem_props_get_bool(props, b"RotationActive", None),
            "rotation_order": fbx_importer.elem_props_get_enum(props, b"RotationOrder", None),
            "inherit_type": fbx_importer.elem_props_get_enum(props, b"InheritType", None),
        }

    parents_by_child = {}
    non_model_oo_parents_by_child = {}
    for connection in fbx_importer.elem_find_iter(connections, b"C"):
        values = connection.props
        if len(values) >= 3 and values[0] == b"OO":
            child_id, parent_id = int(values[1]), int(values[2])
            if child_id in models and parent_id in models:
                parents_by_child.setdefault(child_id, set()).add(parent_id)
            elif child_id in models:
                non_model_oo_parents_by_child.setdefault(child_id, set()).add(parent_id)

    by_name = {}
    for model_id, model in models.items():
        by_name.setdefault(model["name"].casefold(), []).append(model_id)

    targets = {}
    for target_name in target_names:
        matches = by_name.get(target_name.casefold(), [])
        if len(matches) != 1:
            raise RuntimeError(
                "Expected exactly one source FBX Model named %s; found %d"
                % (target_name, len(matches))
            )
        chain = []
        seen = {matches[0]}
        cursor = matches[0]
        while cursor in parents_by_child:
            parent_ids = parents_by_child[cursor]
            if len(parent_ids) != 1:
                model_label = models.get(cursor, {}).get("name", str(cursor))
                raise RuntimeError(
                    "Ambiguous OO parent chain for audited Model %s (%s): %s"
                    % (model_label, cursor, sorted(parent_ids))
                )
            parent_id = next(iter(parent_ids))
            if parent_id in seen:
                raise RuntimeError("Cycle detected in source FBX Model hierarchy")
            seen.add(parent_id)
            parent = models.get(parent_id)
            if parent is None:
                break
            chain.append({"id": parent_id, "name": parent["name"]})
            cursor = parent_id
        targets[target_name] = {
            "model": models[matches[0]],
            "parent_chain_root_to_parent": list(reversed(chain)),
        }

    return {
        "fbx_version": int(version),
        "model_count": len(models),
        "targets": targets,
        "non_model_oo_parent_counts_for_targets": {
            target_name: len(non_model_oo_parents_by_child.get(target["model"]["id"], set()))
            for target_name, target in targets.items()
        },
        "method": "raw_source_fbx_model_properties_and_OO_connections_read_only",
        "source_values_read_only": True,
    }

def fbx_operator_rna_properties():
    properties = bpy.ops.import_scene.fbx.get_rna_type().properties
    return sorted(prop.identifier for prop in properties
                  if prop.identifier not in {"rna_type", "filepath", "directory", "files", "filter_glob"})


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

def object_transform_diagnostics(obj, joint_head_world):
    """Describe imported transforms and AABB geometry without inferring anatomy.

    STL has no unit/axis metadata. Object scale == 1 is not proof that source
    transforms were baked into vertices, so this report never makes that claim.
    """
    local_corners = [Vector(corner) for corner in obj.bound_box]
    local_min = [min(point[i] for point in local_corners) for i in range(3)]
    local_max = [max(point[i] for point in local_corners) for i in range(3)]
    local_dimensions = [local_max[i] - local_min[i] for i in range(3)]
    world_bounds = bounds(obj)
    axis_names = ("X", "Y", "Z")
    longest_axis = max(range(3), key=lambda index: world_bounds["dimensions"][index])
    center = Vector(world_bounds["center"])
    return {
        "matrix_world": matrix_rows(obj.matrix_world),
        "matrix_basis": matrix_rows(obj.matrix_basis),
        "location": vector(obj.location),
        "rotation_euler": vector(obj.rotation_euler),
        "object_scale_local": vector(obj.scale),
        "object_scale_world": vector(obj.matrix_world.to_scale()),
        "local_aabb_dimensions": local_dimensions,
        "world_aabb_dimensions": world_bounds["dimensions"],
        "world_aabb_center": world_bounds["center"],
        "world_aabb_longest_extent_axis": axis_names[longest_axis],
        "joint_head_to_world_aabb_center_distance_m": float((center - joint_head_world).length),
        "scale_baked_into_vertices": "NOT_INFERABLE_FROM_OBJECT_SCALE_ALONE",
        "axis_interpretation": "WORLD_AABB_AXIS_ONLY_NOT_ANATOMICAL_ORIENTATION",
        "units_and_handedness": "INHERITED_FROM_SOURCE_METADATA; NOT_INFERRED_FROM_BOUNDS",
    }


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



def render_visual_previews(output_dir, cranium, mandible, rig, meshes):
    """Render anatomy-only review views with exact native MHR joint markers.

    MHR body meshes are hidden only during these renders, so they cannot occlude
    the internal reference anatomy. Their render visibility is restored afterward.
    No source vertices, rig data, weights, or attachment transforms are changed.
    """
    output_dir.mkdir(parents=True, exist_ok=True)
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE_NEXT"
    scene.render.resolution_x = 1200
    scene.render.resolution_y = 1200
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.film_transparent = False
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.image_settings.color_depth = "8"
    scene.render.image_settings.compression = 20
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Medium High Contrast"
    scene.view_settings.exposure = -0.8

    def material(name, color):
        mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
        mat.diffuse_color = (*color, 1.0)
        mat.use_nodes = True
        shader = mat.node_tree.nodes.get("Principled BSDF")
        if shader:
            shader.inputs["Base Color"].default_value = (*color, 1.0)
            shader.inputs["Roughness"].default_value = 0.72
        return mat

    # Preserve the imported source material slots in the saved calibration scene.
    # Review-only materials are restored after rendering; source appearance is not edited.
    original_materials = {
        obj: list(obj.data.materials) for obj in (cranium, mandible)
    }
    cranium.data.materials.clear()
    cranium.data.materials.append(material("Review_Cranium_Matte", (0.38, 0.46, 0.56)))
    mandible.data.materials.clear()
    mandible.data.materials.append(material("Review_Mandible_Matte", (0.62, 0.28, 0.09)))

    # Calculate framing from both anatomy objects and the native target joints.
    points = []
    for obj in (cranium, mandible):
        points.extend(obj.matrix_world @ Vector(corner) for corner in obj.bound_box)
    joint_points = {}
    for name in JOINTS:
        bone = rig.data.bones[name]
        head = rig.matrix_world @ bone.head_local
        tail = rig.matrix_world @ bone.tail_local
        joint_points[name] = (head.copy(), tail.copy())
        points.extend((head, tail))
    minimum = Vector(tuple(min(p[i] for p in points) for i in range(3)))
    maximum = Vector(tuple(max(p[i] for p in points) for i in range(3)))
    target = (minimum + maximum) * 0.5
    extent = max(maximum[i] - minimum[i] for i in range(3))
    if not math.isfinite(extent) or extent <= 0:
        raise RuntimeError("Invalid combined anatomy/joint preview bounds")
    distance = extent * 4.0
    ortho_scale = extent * 1.42

    if scene.world is None:
        scene.world = bpy.data.worlds.new("ReviewWorld")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.025, 0.032, 0.045, 1.0)
    scene.world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.35

    helper_collection = bpy.data.collections.new("REVIEW_ONLY_MHR_JOINT_MARKERS")
    scene.collection.children.link(helper_collection)
    head_material = material("Review_c_head_marker", (0.08, 0.68, 0.82))
    jaw_material = material("Review_c_jaw_marker", (0.95, 0.42, 0.08))

    def add_marker(name, location, mat, radius):
        bpy.ops.mesh.primitive_uv_sphere_add(segments=16, ring_count=8, radius=radius, location=location)
        obj = bpy.context.object
        obj.name = name
        for collection in list(obj.users_collection):
            collection.objects.unlink(obj)
        helper_collection.objects.link(obj)
        obj.data.materials.append(mat)
        for polygon in obj.data.polygons:
            polygon.use_smooth = True
        return obj

    def add_bone_guide(name, start_point, end_point, mat):
        curve = bpy.data.curves.new(name + "_curve", "CURVE")
        curve.dimensions = "3D"
        curve.resolution_u = 1
        curve.bevel_depth = max(extent * 0.006, 0.0007)
        curve.bevel_resolution = 2
        spline = curve.splines.new("POLY")
        spline.points.add(1)
        spline.points[0].co = (*start_point, 1.0)
        spline.points[1].co = (*end_point, 1.0)
        obj = bpy.data.objects.new(name, curve)
        helper_collection.objects.link(obj)
        obj.data.materials.append(mat)
        return obj

    for joint_name, (head, tail) in joint_points.items():
        mat = head_material if joint_name == "c_head" else jaw_material
        add_bone_guide("Review_" + joint_name + "_axis", head, tail, mat)
        add_marker("Review_" + joint_name + "_pivot", head, mat, max(extent * 0.022, 0.0025))
        add_marker("Review_" + joint_name + "_tail", tail, mat, max(extent * 0.014, 0.0018))

    def point_to_object_bounds_distance(point, obj):
        corners = [obj.matrix_world @ Vector(corner) for corner in obj.bound_box]
        lo = [min(p[i] for p in corners) for i in range(3)]
        hi = [max(p[i] for p in corners) for i in range(3)]
        delta = [max(lo[i] - point[i], 0.0, point[i] - hi[i]) for i in range(3)]
        return math.sqrt(sum(value * value for value in delta))

    def point_to_surface_diagnostic(point_world, obj, depsgraph):
        # Build the BVH from evaluated vertices transformed into world space.
        # This makes nearest-point distance correct even with non-uniform scale.
        evaluated = obj.evaluated_get(depsgraph)
        mesh = evaluated.to_mesh()
        try:
            world_vertices = [evaluated.matrix_world @ vertex.co for vertex in mesh.vertices]
            polygons = [list(poly.vertices) for poly in mesh.polygons]
            tree = BVHTree.FromPolygons(world_vertices, polygons, all_triangles=False, epsilon=0.0)
            nearest = tree.find_nearest(point_world)
            if nearest is None or nearest[0] is None:
                raise RuntimeError(f"Could not query nearest surface on {obj.name}")
            nearest_world, _normal, face_index, distance = nearest
            return {
                "distance_m": float(distance),
                "nearest_surface_point_world": vector(nearest_world),
                "face_index": int(face_index),
            }
        finally:
            evaluated.to_mesh_clear()

    # AABB and nearest-surface distances are proximity diagnostics only. They
    # are not anatomical landmarks and must never generate attachment transforms.
    depsgraph = bpy.context.evaluated_depsgraph_get()
    head_surface = point_to_surface_diagnostic(joint_points["c_head"][0], cranium, depsgraph)
    jaw_surface = point_to_surface_diagnostic(joint_points["c_jaw"][0], mandible, depsgraph)
    alignment_diagnostics = {
        "c_head_to_cranium_bounds_distance_m": point_to_object_bounds_distance(joint_points["c_head"][0], cranium),
        "c_jaw_to_mandible_bounds_distance_m": point_to_object_bounds_distance(joint_points["c_jaw"][0], mandible),
        "c_head_to_cranium_bounds_center_distance_m": float(
            (Vector(bounds(cranium)["center"]) - joint_points["c_head"][0]).length),
        "c_jaw_to_mandible_bounds_center_distance_m": float(
            (Vector(bounds(mandible)["center"]) - joint_points["c_jaw"][0]).length),
        "cranium_object_transform": object_transform_diagnostics(cranium, joint_points["c_head"][0]),
        "mandible_object_transform": object_transform_diagnostics(mandible, joint_points["c_jaw"][0]),
        "c_head_to_cranium_surface": head_surface,
        "c_jaw_to_mandible_surface": jaw_surface,
        "method": "joint_head_to_world_AABB_bounds_center_and_evaluated_mesh_nearest_surface_proximity_only_not_anatomical_calibration",
        "center_distance_is_not_surface_distance": True,
        "axis_and_scale_are_descriptive_not_registration_inputs": True,
    }

    # Inspect neighboring native facial joints as candidates only. Their names
    # do not establish anatomical equivalence or authorize a different target.
    candidate_joint_diagnostics = {}
    for name in sorted(rig.data.bones.keys()):
        bone = rig.data.bones.get(name)
        if bone is None:
            continue
        head_world = rig.matrix_world @ bone.head_local
        tail_world = rig.matrix_world @ bone.tail_local
        candidate_joint_diagnostics[name] = {
            "parent": bone.parent.name if bone.parent else None,
            "head_world": vector(head_world),
            "tail_world": vector(tail_world),
            "to_cranium_surface": point_to_surface_diagnostic(head_world, cranium, depsgraph),
            "to_mandible_surface": point_to_surface_diagnostic(head_world, mandible, depsgraph),
        }

    key_data = bpy.data.lights.new("ReviewKey", type="AREA")
    key_data.energy = 260
    key_data.shape = "DISK"
    key_data.size = extent * 2.2
    key = bpy.data.objects.new("ReviewKey", key_data)
    scene.collection.objects.link(key)
    key.location = target + Vector((distance * 0.7, -distance, distance * 0.8))
    key.rotation_euler = (target - key.location).to_track_quat("-Z", "Y").to_euler()

    fill_data = bpy.data.lights.new("ReviewFill", type="AREA")
    fill_data.energy = 110
    fill_data.size = extent * 2.8
    fill = bpy.data.objects.new("ReviewFill", fill_data)
    scene.collection.objects.link(fill)
    fill.location = target + Vector((-distance * 0.8, -distance * 0.5, distance * 0.25))
    fill.rotation_euler = (target - fill.location).to_track_quat("-Z", "Y").to_euler()

    camera_data = bpy.data.cameras.new("ReviewCamera")
    camera_data.type = "ORTHO"
    camera_data.ortho_scale = ortho_scale
    camera = bpy.data.objects.new("ReviewCamera", camera_data)
    scene.collection.objects.link(camera)
    scene.camera = camera

    views = {
        "front": Vector((0.0, -distance, 0.0)),
        "rear": Vector((0.0, distance, 0.0)),
        "left": Vector((-distance, 0.0, 0.0)),
        "right": Vector((distance, 0.0, 0.0)),
        "top": Vector((0.0, 0.0, distance)),
        "bottom": Vector((0.0, 0.0, -distance)),
        "three_quarter_left": Vector((-distance, -distance, distance * 0.15)),
        "three_quarter_right": Vector((distance, -distance, distance * 0.15)),
    }
    # Render through a strict allowlist. Hiding only the known MHR mesh list is
    # insufficient: imported FBX/glTF helper objects or additional mesh objects
    # can otherwise leak into the preview and make an invalid alignment look real.
    allowed_render_objects = {cranium, mandible, key, fill, camera}
    allowed_render_objects.update(list(helper_collection.objects))
    scene_visibility_state = [(obj, bool(obj.hide_render)) for obj in list(scene.objects)]
    hidden_scene_objects = []
    outputs = []
    try:
        for obj, _ in scene_visibility_state:
            if obj not in allowed_render_objects:
                obj.hide_render = True
                hidden_scene_objects.append(obj.name)
            else:
                obj.hide_render = False
        if cranium.hide_render or mandible.hide_render:
            raise RuntimeError("Anatomy review meshes must remain render-visible")
        for view, offset in views.items():
            camera.location = target + offset
            camera.rotation_euler = (target - camera.location).to_track_quat("-Z", "Y").to_euler()
            # Keep review lighting camera-relative so rear/bottom views receive
            # the same readable illumination as front/side views. These lights
            # affect previews only; imported source materials and transforms are restored.
            camera_basis = camera.rotation_euler.to_matrix()
            camera_right = camera_basis @ Vector((1.0, 0.0, 0.0))
            camera_up = camera_basis @ Vector((0.0, 1.0, 0.0))
            key.location = camera.location + camera_right * (distance * 0.32) + camera_up * (distance * 0.42)
            key.rotation_euler = (target - key.location).to_track_quat("-Z", "Y").to_euler()
            fill.location = camera.location - camera_right * (distance * 0.38) - camera_up * (distance * 0.18)
            fill.rotation_euler = (target - fill.location).to_track_quat("-Z", "Y").to_euler()
            path = (output_dir / f"skull_mhr_{view}.png").resolve()
            scene.render.filepath = str(path)
            bpy.ops.render.render(write_still=True)
            if not path.is_file() or path.stat().st_size < 1000:
                raise RuntimeError(f"Visual preview was not created: {path}")
            outputs.append({"view": view, "file": path.name, "bytes": path.stat().st_size})
    finally:
        for obj, was_hidden in scene_visibility_state:
            obj.hide_render = was_hidden
        for obj, materials in original_materials.items():
            obj.data.materials.clear()
            for source_material in materials:
                obj.data.materials.append(source_material)

    return {
        "images": outputs,
        "mode": "isolated_anatomy_with_native_joint_markers",
        "hidden_scene_objects_during_render": hidden_scene_objects,
        "hidden_mhr_meshes_during_render": [obj.name for obj in meshes],
        "joint_markers": {
            name: {"head_world": vector(head), "tail_world": vector(tail)}
            for name, (head, tail) in joint_points.items()
        },
        "combined_bounds_world": {"min": vector(minimum), "max": vector(maximum)},
        "alignment_diagnostics": alignment_diagnostics,
        "candidate_joint_diagnostics": candidate_joint_diagnostics,
        "candidate_joint_method": "native_joint_head_to_evaluated_surface_proximity_only_no_anatomical_mapping",
        "alignment_warnings": [
            key for key, value in alignment_diagnostics.items()
            if key.endswith("_distance_m") and isinstance(value, (int, float)) and value > 0.01
        ] + [
            "c_head_to_cranium_surface_distance_m"
            for value in (head_surface["distance_m"],) if value > 0.01
        ] + [
            "c_jaw_to_mandible_surface_distance_m"
            for value in (jaw_surface["distance_m"],) if value > 0.01
        ],
        "attachment_created": False,
        "attachment_mode": "none_measurement_only",
        "attachment_targets_intent": {"skull": "c_head", "mandible": "c_jaw"},
        "source_mesh_transforms_preserved": True,
        "jaw_pivot_validation": "REVIEW_REQUIRED_MISMATCH" if jaw_surface["distance_m"] > 0.01 else "PENDING_REVIEW",
        "jaw_pivot_surface_distance_m": jaw_surface["distance_m"],
    }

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
    scene_units_before_import = scene_unit_settings(bpy.context.scene)
    embedded_fbx_settings = fbx_embedded_global_settings(a.mhr_fbx.resolve())
    source_fbx_model_audit = fbx_source_model_node_audit(a.mhr_fbx.resolve())
    bpy.ops.import_scene.fbx(filepath=str(a.mhr_fbx.resolve()), **FBX_IMPORT_SETTINGS)
    scene_units_after_import = scene_unit_settings(bpy.context.scene)
    if scene_units_before_import != scene_units_after_import:
        raise RuntimeError("FBX import unexpectedly changed Blender scene unit settings")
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
    # Measurement-only preflight: do not create vertex groups or armature modifiers.
    # Native landmarks and neutral-pose alignment must be reviewed before any binding.
    after, after_bones = rig_state(rig, meshes)
    if before != after or bone_rows != after_bones: raise RuntimeError("MHR bones, rest pose, weights or geometry changed during import")
    # Export the complete immutable native rig inventory, not only the two
    # intended attachment targets. This makes coordinate-frame diagnosis
    # evidence-based across the full 126-joint hierarchy.
    joints = {}
    for b in sorted(rig.data.bones, key=lambda item: item.name):
        joints[b.name] = {
            "parent": b.parent.name if b.parent else None,
            "use_deform": bool(b.use_deform),
            "length_armature_local": float(b.length),
            "rest_world_matrix": matrix_rows(rig.matrix_world @ b.matrix_local),
            "head_armature_local": vector(b.head_local),
            "tail_armature_local": vector(b.tail_local),
            "head_world": vector(rig.matrix_world @ b.head_local),
            "tail_world": vector(rig.matrix_world @ b.tail_local),
        }
    mesh_rows = [{"name": o.name, "vertices": len(o.data.vertices), "polygons": len(o.data.polygons),
                  "bounds_world": bounds(o), "world_matrix": matrix_rows(o.matrix_world),
                  "world_scale": vector(o.matrix_world.to_scale())} for o in (cranium, mandible)]
    report = {"schema_version": 7, "status": "MEASUREMENT_SCENE_BUILT_NO_ATTACHMENT",
      "blender_version": bpy.app.version_string,
      "source_files": {"mhr_fbx": a.mhr_fbx.name, "skull_glb": a.skull_glb.name},
      "mhr": {"armature": rig.name, "joint_count": len(rig.data.bones),
        "fbx_import": {"operator": "bpy.ops.import_scene.fbx",
          "settings": dict(FBX_IMPORT_SETTINGS),
          "operator_rna_properties": fbx_operator_rna_properties(),
          "axis_source": "embedded_fbx_global_settings",
          "manual_axis_override_applied": False,
          "embedded_axis_unit_metadata": embedded_fbx_settings,
          "source_model_node_audit": source_fbx_model_audit},
        "scene_unit_settings": {"before_import": scene_units_before_import,
          "after_import": scene_units_after_import},
        "armature_object_transform": {"matrix_world": matrix_rows(rig.matrix_world),
          "matrix_basis": matrix_rows(rig.matrix_basis), "location": vector(rig.location),
          "rotation_euler": vector(rig.rotation_euler), "scale": vector(rig.scale)},
        "joint_signature_sha256": before["joints"], "skin_weight_signature_sha256": before["weights"],
        "mesh_geometry_signature_sha256": before["geometry"], "joints": joints},
      "skull_reference": {"mesh_objects": mesh_rows, "cranium_object": cranium.name, "mandible_object": mandible.name},
      "registration_review": {
        "status": "BLOCKED_NO_REVIEWED_LANDMARKS",
        "method": "paired_rigid_landmark_registration_without_scale",
        "minimum_correspondences": 3,
        "recommended_correspondences": 6,
        "required_anatomical_review": [
          "nasion", "bregma", "basion",
          "left_mandibular_condyle", "right_mandibular_condyle",
          "left_temporal_articular_surface", "right_temporal_articular_surface"
        ],
        "fit_residuals": None,
        "transform_computed": False,
        "transform_applied": False,
        "source_geometry_modified": False,
        "reason": "No reviewed homologous landmark pairs are present; do not infer registration from bounds, object scale, centroid, or longest axis."
      },
      "attachment": {"cranium_target": "c_head", "mandible_target": "c_jaw", "transforms_calibrated": False,
        "objects_parented": False, "rigid_armature_bindings_created": False,
        "binding_mode": "none",
        "source_mesh_transforms_preserved": True, "mhr_rig_modified": False,
        "mhr_body_weights_modified": False, "weights_transferred": False, "meshes_welded": False,
        "jaw_pivot_validation": "PENDING_REVIEW",
        "reason": "Measurement-only scene. No attachment, parenting, vertex groups or Armature modifiers are created until reviewed anatomical landmarks and neutral alignment are approved."},
      "validation": {"mhr_126_immutable_contract": "PASS", "mhr_joint_signature_stable_during_import": "PASS",
        "mhr_skin_weights_stable_during_import": "PASS", "mhr_mesh_geometry_stable_during_import": "PASS",
        "separate_nonempty_skull_and_mandible": "PASS", "rigid_attachment_binding": "NOT_CREATED_BY_DESIGN", "neutral_alignment": "PENDING_REVIEW",
        "jaw_articulation": "PENDING", "facial_runtime": "NOT_TESTED", "blender_visual_review": "PENDING", "ue56_runtime": "PENDING"}}
    a.output_blend.parent.mkdir(parents=True, exist_ok=True); a.report.parent.mkdir(parents=True, exist_ok=True)
    preview_report = render_visual_previews(a.output_blend.parent / "previews", cranium, mandible, rig, meshes)
    report["visual_previews"] = preview_report
    report["attachment"]["jaw_pivot_validation"] = preview_report["jaw_pivot_validation"]
    report["attachment"]["jaw_pivot_surface_distance_m"] = preview_report["jaw_pivot_surface_distance_m"]
    report["validation"]["visual_preview_render"] = "PASS"
    bpy.ops.wm.save_as_mainfile(filepath=str(a.output_blend.resolve()))
    tmp = a.report.with_name(a.report.name + ".tmp")
    tmp.write_text(json.dumps(report, ensure_ascii=False, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    tmp.replace(a.report)
    print(json.dumps({"status": report["status"], "joint_count": 126, "signatures": before, "attachment_created": False, "bindings": None}))
    return 0

if __name__ == "__main__": raise SystemExit(main())
