"""Extract licensed skull and mandible meshes as a non-destructive anatomy reference layer."""
import argparse, hashlib, json, math, sys
from pathlib import Path
SOURCE_COMMIT = "c050aa7b1bc56ceed668199b01ea017341928d7b"
EXPECTED_KEYS = ("skull", "mandible")

def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""): digest.update(chunk)
    return digest.hexdigest()


def read_glb_json_document(filepath):
    """Read the JSON chunk from a GLB without decoding or modifying its binary assets."""
    import struct
    data = Path(filepath).read_bytes()
    if len(data) < 20 or data[:4] != b"glTF":
        raise ValueError("Source node audit requires a binary GLB file")
    magic, version, declared_length = struct.unpack_from("<4sII", data, 0)
    if version != 2 or declared_length != len(data):
        raise ValueError("Invalid GLB header/version/declared length")
    offset = 12
    while offset + 8 <= len(data):
        chunk_length, chunk_type = struct.unpack_from("<II", data, offset)
        offset += 8
        end = offset + chunk_length
        if end > len(data):
            raise ValueError("GLB chunk extends beyond declared file length")
        if chunk_type == 0x4E4F534A:
            return json.loads(data[offset:end].decode("utf-8").rstrip(" \x00"))
        offset = end
    raise ValueError("GLB JSON chunk was not found")


def source_glb_node_transform_audit(filepath):
    """Capture authored node TRS/matrix and ancestry from the exact downloaded source GLB."""
    document = read_glb_json_document(filepath)
    nodes = document.get("nodes", [])
    if not isinstance(nodes, list):
        raise ValueError("GLB nodes must be an array")
    parents = {}
    for parent_index, node in enumerate(nodes):
        if not isinstance(node, dict):
            raise ValueError("GLB node %s must be an object" % parent_index)
        children = node.get("children", [])
        if not isinstance(children, list):
            raise ValueError("GLB node %s children must be an array" % parent_index)
        for child_index in children:
            if type(child_index) is not int or child_index < 0 or child_index >= len(nodes):
                raise ValueError("Invalid child node index %r on node %s" % (child_index, parent_index))
            if child_index in parents:
                raise ValueError("GLB node has more than one parent: %s" % child_index)
            parents[child_index] = parent_index

    result = {}
    for key in EXPECTED_KEYS:
        matches = [(index, node) for index, node in enumerate(nodes)
                   if str(node.get("name", "")).casefold() == key]
        if len(matches) != 1:
            raise ValueError("Expected exactly one source GLB node named '%s'; found %d" % (key, len(matches)))
        index, node = matches[0]
        chain = []
        visited = {index}
        cursor = parents.get(index)
        while cursor is not None:
            if cursor in visited:
                raise ValueError("Cycle detected in GLB node hierarchy at node %s" % cursor)
            visited.add(cursor)
            parent_node = nodes[cursor]
            chain.append({"index": cursor, "name": parent_node.get("name")})
            cursor = parents.get(cursor)
        result[key] = {
            "node_index": index,
            "node_name": node.get("name"),
            "parent_chain_root_to_parent": list(reversed(chain)),
            "mesh_index": node.get("mesh"),
            "children": node.get("children", []),
            "matrix": node.get("matrix"),
            "translation": node.get("translation"),
            "rotation": node.get("rotation"),
            "scale": node.get("scale"),
            "authored_transform_representation": "matrix" if "matrix" in node else "TRS/default",
            "source_node_transform_read_only": True,
        }
    return {
        "source_file": Path(filepath).name,
        "source_sha256": sha256(Path(filepath)),
        "gltf_asset": document.get("asset", {}),
        "scene_index": document.get("scene"),
        "nodes": result,
        "coordinate_values_are_source_glTF_values": True,
        "transform_applied_by_audit": False,
    }


def read_source_node_transform_audit(filepath):
    """Load a precomputed audit JSON or audit the original binary GLB directly."""
    path = Path(filepath)
    try:
        payload = path.read_bytes()
    except OSError as error:
        raise ValueError("Source node audit file cannot be read") from error
    if payload[:4] == b"glTF":
        return source_glb_node_transform_audit(path)
    try:
        audit = json.loads(payload.decode("utf-8"))
    except (UnicodeError, json.JSONDecodeError) as error:
        raise ValueError("Source node audit must be valid UTF-8 JSON or a binary GLB") from error
    if not isinstance(audit, dict):
        raise ValueError("Source node audit root must be an object")
    if not isinstance(audit.get("source_file"), str) or not audit["source_file"]:
        raise ValueError("Source node audit is missing source_file")
    source_hash = audit.get("source_sha256")
    if not isinstance(source_hash, str) or len(source_hash) != 64 or any(c not in "0123456789abcdef" for c in source_hash.lower()):
        raise ValueError("Source node audit has an invalid source_sha256")
    if audit.get("coordinate_values_are_source_glTF_values") is not True:
        raise ValueError("Source node audit must preserve authored glTF coordinate values")
    if audit.get("transform_applied_by_audit") is not False:
        raise ValueError("Source node audit must not apply transforms")
    nodes = audit.get("nodes")
    if not isinstance(nodes, dict) or set(nodes) != set(EXPECTED_KEYS):
        raise ValueError("Source node audit must contain exactly skull and mandible nodes")
    for key in EXPECTED_KEYS:
        node = nodes[key]
        if not isinstance(node, dict) or str(node.get("node_name", "")).casefold() != key:
            raise ValueError("Source node audit has an invalid '%s' node record" % key)
        if node.get("source_node_transform_read_only") is not True:
            raise ValueError("Source node audit '%s' transform must be read-only" % key)
    return audit

def object_bounds(objects):
    from mathutils import Vector
    points = [obj.matrix_world @ Vector(corner) for obj in objects if obj.type == "MESH" for corner in obj.bound_box]
    if not points: raise RuntimeError("Extracted anatomy has no mesh bounds")
    return {"min": [min(p[i] for p in points) for i in range(3)], "max": [max(p[i] for p in points) for i in range(3)]}

def remove_exact_duplicate_faces(obj):
    """Remove only faces with identical world-space triangle/polygon vertex coordinates.

    This is deliberately conservative: no welding, remeshing, hole filling, smoothing,
    normal recalculation, or changes to the upstream source file.
    """
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    seen = {}
    duplicates = []
    for face in bm.faces:
        coords = []
        for vertex in face.verts:
            point = obj.matrix_world @ vertex.co
            coords.append(tuple(round(float(point[i]), 7) for i in range(3)))
        key = tuple(sorted(coords))
        if key in seen:
            duplicates.append(face)
        else:
            seen[key] = face
    removed = len(duplicates)
    if duplicates:
        bmesh.ops.delete(bm, geom=duplicates, context="FACES")
        loose = [v for v in bm.verts if not v.link_faces]
        if loose:
            bmesh.ops.delete(bm, geom=loose, context="VERTS")
        bm.to_mesh(obj.data)
        obj.data.update()
    bm.free()
    return removed

def remove_degenerate_faces(obj, area_tolerance=1e-15):
    """Remove only zero-area faces from the derived reference mesh.

    The upstream downloaded asset is never modified. Face area is measured after
    the object world transform; no vertex welding, movement, remeshing or hole fill.
    """
    import bmesh
    if area_tolerance < 0:
        raise ValueError("Degenerate face area tolerance must be non-negative")
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.faces.ensure_lookup_table()
    degenerate = []
    for face in bm.faces:
        points = [obj.matrix_world @ vertex.co for vertex in face.verts]
        area = 0.0
        if len(points) >= 3:
            origin = points[0]
            for index in range(1, len(points) - 1):
                area += 0.5 * (points[index] - origin).cross(points[index + 1] - origin).length
        if area <= area_tolerance:
            degenerate.append(face)
    removed = len(degenerate)
    if degenerate:
        bmesh.ops.delete(bm, geom=degenerate, context="FACES")
        loose = [vertex for vertex in bm.verts if not vertex.link_faces]
        if loose:
            bmesh.ops.delete(bm, geom=loose, context="VERTS")
        bm.to_mesh(obj.data)
        obj.data.update()
    bm.free()
    return removed


def mesh_component_face_groups(obj, tolerance=1e-6):
    """Group faces by shared geometric edges, independent of exported vertex indices.

    glTF may split one geometric vertex into several records at normal/UV/material
    seams. Comparing quantized world-space edge endpoints keeps those seams from
    being misreported as disconnected anatomy. This is diagnostic only: no mesh
    vertices are welded or modified.
    """
    import bmesh
    if tolerance <= 0:
        raise ValueError("Component audit tolerance must be positive")
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.faces.ensure_lookup_table()
    bm.faces.index_update()
    edge_faces = {}
    for face in bm.faces:
        for edge in face.edges:
            endpoints = []
            for vertex in edge.verts:
                point = obj.matrix_world @ vertex.co
                endpoints.append(tuple(int(round(float(point[i]) / tolerance)) for i in range(3)))
            key = tuple(sorted(endpoints))
            edge_faces.setdefault(key, []).append(face)

    unseen = set(bm.faces)
    groups = []
    while unseen:
        seed = unseen.pop()
        stack = [seed]
        faces = [seed]
        while stack:
            face = stack.pop()
            for edge in face.edges:
                endpoints = []
                for vertex in edge.verts:
                    point = obj.matrix_world @ vertex.co
                    endpoints.append(tuple(int(round(float(point[i]) / tolerance)) for i in range(3)))
                key = tuple(sorted(endpoints))
                for neighbor in edge_faces.get(key, ()):
                    if neighbor in unseen:
                        unseen.remove(neighbor)
                        stack.append(neighbor)
                        faces.append(neighbor)
        groups.append([face.index for face in faces])
    bm.free()
    return groups


def mesh_component_stats(obj):
    """Report edge-connected face islands without merging or deleting geometry."""
    groups = mesh_component_face_groups(obj)
    sizes = sorted((len(group) for group in groups), reverse=True)
    small = [size for size in sizes if size < 10]
    return {
        "connectivity": "shared_geometric_edges",
        "coordinate_tolerance_world": 1e-6,
        "connected_components": len(sizes),
        "components_under_10_faces": len(small),
        "faces_in_components_under_10": sum(small),
        "largest_component_faces": sizes[0] if sizes else 0
    }


def polygon_world_areas(obj):
    """Calculate polygon areas after the object's world transform, in world units."""
    obj.data.calc_loop_triangles()
    areas = [0.0] * len(obj.data.polygons)
    for triangle in obj.data.loop_triangles:
        points = [obj.matrix_world @ obj.data.vertices[index].co for index in triangle.vertices]
        edge_a = points[1] - points[0]
        edge_b = points[2] - points[0]
        areas[triangle.polygon_index] += 0.5 * edge_a.cross(edge_b).length
    return areas


def mesh_component_details(obj):
    """Describe every edge-connected face island; diagnostics only, no geometry edits."""
    groups = mesh_component_face_groups(obj)
    world_areas = polygon_world_areas(obj)
    components = []
    for face_indices in groups:
        polygons = [obj.data.polygons[index] for index in face_indices]
        vertex_indices = {vertex_index for face in polygons for vertex_index in face.vertices}
        world = [obj.matrix_world @ obj.data.vertices[index].co for index in vertex_indices]
        minimum = [min(float(point[i]) for point in world) for i in range(3)]
        maximum = [max(float(point[i]) for point in world) for i in range(3)]
        center = [sum(float(point[i]) for point in world) / len(world) for i in range(3)]
        components.append({
            "face_count": len(polygons),
            "vertex_count": len(vertex_indices),
            "surface_area_world": sum(world_areas[index] for index in face_indices),
            "bounds_world": {"min": minimum, "max": maximum},
            "centroid_world": center,
        })
    components.sort(key=lambda item: (-item["face_count"], item["centroid_world"]))
    for index, item in enumerate(components, 1):
        item["component_id"] = index
        item["size_class"] = (
            "tiny" if item["face_count"] < 10 else
            "small" if item["face_count"] < 100 else
            "medium" if item["face_count"] < 1000 else "large"
        )
    return {
        "connectivity": "shared_geometric_edges",
        "coordinate_tolerance_world": 1e-6,
        "component_count": len(components),
        "tiny_component_count": sum(item["size_class"] == "tiny" for item in components),
        "small_component_count": sum(item["size_class"] == "small" for item in components),
        "medium_component_count": sum(item["size_class"] == "medium" for item in components),
        "large_component_count": sum(item["size_class"] == "large" for item in components),
        "components": components,
        "interpretation": "Descriptive geometry only; component size does not establish whether a fragment is anatomical or noise.",
    }


def matrix_rows(matrix):
    """Serialize a Blender 4x4 matrix without applying or modifying it."""
    return [[float(matrix[row][column]) for column in range(4)] for row in range(4)]


def object_transform_audit(obj):
    """Capture imported glTF node transforms before export for provenance diagnostics."""
    parent_chain = []
    parent = obj.parent
    while parent is not None:
        parent_chain.append(parent.name)
        parent = parent.parent
    return {
        "capture_stage": "after_gltf_import_before_export",
        "parent": obj.parent.name if obj.parent else None,
        "parent_chain": parent_chain,
        "matrix_basis": matrix_rows(obj.matrix_basis),
        "matrix_local": matrix_rows(obj.matrix_local),
        "matrix_parent_inverse": matrix_rows(obj.matrix_parent_inverse),
        "matrix_world": matrix_rows(obj.matrix_world),
        "location": [float(value) for value in obj.location],
        "rotation_euler": [float(value) for value in obj.rotation_euler],
        "scale": [float(value) for value in obj.scale],
        "dimensions_world": [float(value) for value in obj.dimensions],
        "transform_applied_by_audit": False,
    }


def validate_exported_asset(filepath, kind):
    """Re-import an exported asset and audit the geometry that downstream tools receive."""
    import bpy
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    if kind == "GLB":
        bpy.ops.import_scene.gltf(filepath=str(filepath.resolve()))
    elif kind == "FBX":
        bpy.ops.import_scene.fbx(filepath=str(filepath.resolve()), use_anim=False)
    else:
        raise ValueError("Unsupported export validation kind: " + kind)
    meshes = [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]
    if len(meshes) != 2:
        raise RuntimeError("%s export must re-import as exactly two separate mesh objects; found %d" % (kind, len(meshes)))
    names = sorted(obj.name.casefold() for obj in meshes)
    if not any("skull" in name for name in names) or not any("mandible" in name for name in names):
        raise RuntimeError("%s export lost skull/mandible object identity: %s" % (kind, names))
    rows = []
    for obj in meshes:
        if not obj.data.vertices or not obj.data.polygons:
            raise RuntimeError("%s export contains an empty mesh: %s" % (kind, obj.name))
        if any(not math.isfinite(float(c)) for vertex in obj.data.vertices for c in vertex.co):
            raise RuntimeError("%s export contains non-finite coordinates: %s" % (kind, obj.name))
        world_areas = polygon_world_areas(obj)
        zero_area_faces = sum(1 for area in world_areas if area <= 1e-12)
        rows.append({
            "name": obj.name,
            "vertices": len(obj.data.vertices),
            "faces": len(obj.data.polygons),
            "zero_area_faces": zero_area_faces,
            "topology": mesh_component_stats(obj),
            "component_audit": mesh_component_details(obj),
            "bounds_world": {
                "min": [min((obj.matrix_world @ __import__("mathutils").Vector(corner))[i] for corner in obj.bound_box) for i in range(3)],
                "max": [max((obj.matrix_world @ __import__("mathutils").Vector(corner))[i] for corner in obj.bound_box) for i in range(3)]
            }
        })
    for row in rows:
        topology = row["topology"]
        reasons = []
        if row["zero_area_faces"] > 0:
            reasons.append("zero_area_faces")
        if topology["connected_components"] > 10:
            reasons.append("excessive_disconnected_components")
        if topology["components_under_10_faces"] > 0:
            reasons.append("tiny_disconnected_components")
        row["review_reasons"] = reasons
        row["status"] = "REVIEW_REQUIRED" if reasons else "PASS"
    status = "REVIEW_REQUIRED" if any(row["review_reasons"] for row in rows) else "PASS"
    return {"status": status, "mesh_count": len(meshes), "meshes": rows}


def main():
    import bpy
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--source-node-audit", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--fbx-output", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args(argv)
    if not args.source.is_file(): raise FileNotFoundError(args.source)
    if not args.source_node_audit.is_file(): raise FileNotFoundError(args.source_node_audit)
    args.output.parent.mkdir(parents=True, exist_ok=True); args.fbx_output.parent.mkdir(parents=True, exist_ok=True); args.report.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="SELECT"); bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.gltf(filepath=str(args.source.resolve()))
    all_objects = list(bpy.context.scene.objects); selected = []; matched = {}
    for key in EXPECTED_KEYS:
        candidates = [o for o in all_objects if o.type == "MESH" and (o.name.casefold() == key or o.name.casefold().endswith("_" + key) or o.name.casefold().startswith(key + "."))]
        if not candidates:
            for parent in [o for o in all_objects if o.type != "MESH" and o.name.casefold() == key]:
                stack = list(parent.children)
                while stack:
                    child = stack.pop()
                    if child.type == "MESH": candidates.append(child)
                    stack.extend(child.children)
        if not candidates:
            raise RuntimeError("Required catalog object '%s' not found; imported meshes: %s" % (key, [o.name for o in all_objects if o.type == "MESH"]))
        matched[key] = sorted({o.name for o in candidates}); selected.extend(candidates)
    selected = list({o.name: o for o in selected}.values()); rows = []
    for obj in selected:
        if not obj.data.vertices or not obj.data.polygons: raise RuntimeError("Empty mesh: " + obj.name)
        if any(not math.isfinite(float(c)) for vertex in obj.data.vertices for c in vertex.co): raise RuntimeError("Non-finite vertex coordinate: " + obj.name)
        before_vertices = len(obj.data.vertices)
        before_faces = len(obj.data.polygons)
        duplicate_faces_removed = remove_exact_duplicate_faces(obj)
        degenerate_faces_removed = remove_degenerate_faces(obj)
        if not obj.data.vertices or not obj.data.polygons: raise RuntimeError("Geometry cleanup emptied mesh: " + obj.name)
        rows.append({"name": obj.name, "vertices_before_cleanup": before_vertices, "vertices": len(obj.data.vertices), "faces_before_cleanup": before_faces, "faces": len(obj.data.polygons), "duplicate_faces_removed": duplicate_faces_removed, "degenerate_faces_removed": degenerate_faces_removed, "transform_audit": object_transform_audit(obj), "topology": mesh_component_stats(obj), "component_audit": mesh_component_details(obj), "triangles": sum(max(0, len(p.vertices)-2) for p in obj.data.polygons), "materials": [s.material.name if s.material else None for s in obj.material_slots]})
    bounds_before_export = object_bounds(selected)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in selected: obj.select_set(True)
    bpy.context.view_layer.objects.active = selected[0]
    bpy.ops.export_scene.gltf(filepath=str(args.output.resolve()), export_format="GLB", use_selection=True, export_apply=False)
    bpy.ops.export_scene.fbx(filepath=str(args.fbx_output.resolve()), use_selection=True, object_types={"MESH"}, add_leaf_bones=False, bake_space_transform=False, apply_unit_scale=True, axis_forward="-Z", axis_up="Y")
    if not args.output.is_file() or args.output.stat().st_size <= 20: raise RuntimeError("Blender did not produce a valid skull reference GLB")
    if not args.fbx_output.is_file() or args.fbx_output.stat().st_size <= 20: raise RuntimeError("Blender did not produce a valid skull reference FBX")
    glb_validation = validate_exported_asset(args.output, "GLB")
    fbx_validation = validate_exported_asset(args.fbx_output, "FBX")
    report = {"status":"PASS_EXTRACTION" if glb_validation["status"] == "PASS" and fbx_validation["status"] == "PASS" else "EXPORTED_WITH_TOPOLOGY_WARNINGS","source_repository":"https://github.com/MervinR07/open-anatomy-3d","source_commit":SOURCE_COMMIT,"source_file":args.source.name,"source_sha256":sha256(args.source),"source_glb_node_transforms":read_source_node_transform_audit(args.source_node_audit),"license":"CC BY 4.0","attribution_required":True,"catalog_keys":list(EXPECTED_KEYS),"matched_objects":matched,"mesh_objects":rows,"mesh_count":len(rows),"bounds_blender_world":bounds_before_export,"blender_version":bpy.app.version_string,"output_file":args.output.name,"output_bytes":args.output.stat().st_size,"unreal_fbx_file":args.fbx_output.name,"unreal_fbx_bytes":args.fbx_output.stat().st_size,"cleanup_policy":{"exact_duplicate_faces_only":True,"zero_area_faces_only":True,"zero_area_face_tolerance_world":1e-15,"coordinate_precision_world_units":0.0000001,"source_asset_modified":False,"welding_or_remeshing":False,"holes_filled":False,"degenerate_faces_removed_from_derived_reference_only":True,"normals_recalculated":False},"integration_policy":{"separate_anatomy_reference_layer":True,"bound_to_mhr":False,"mhr_126_bone_rig_modified":False,"facial_rig_modified":False,"skin_weights_modified":False,"jaw_articulation_binding":"not implemented; mandible retained separately"},"export_validation":{"glb":glb_validation,"fbx":fbx_validation},"limitations":["Educational visualization asset, not clinically validated.","Visual inspection and UE 5.6 import validation are required.","No automatic fit, skinning, retargeting, or MHR bone modification is performed."]}
    args.report.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"status":report["status"],"mesh_count":report["mesh_count"],"output":str(args.output),"fbx_output":str(args.fbx_output),"duplicate_faces_removed":sum(r["duplicate_faces_removed"] for r in rows),"degenerate_faces_removed":sum(r["degenerate_faces_removed"] for r in rows)}))
    return 0
if __name__ == "__main__": raise SystemExit(main())
