#!/usr/bin/env python3
"""Export the official Meta MHR LOD0 rig as AutoMindAI's canonical 126-bone rig.

This preserves the native MHR armature, hierarchy, meshes and skin groups.
It deliberately does not pretend that the legacy 66-bone procedural avatar has
been retargeted. Run inside Blender 4.2:
  blender --background --python tools/export_mhr_primary_rig.py -- --fbx path/to/lod0.fbx --output out.glb --report out.json
"""
from __future__ import annotations
import argparse
import json
import sys
from pathlib import Path
import bpy

EXPECTED_BONES = 126

def main() -> None:
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser()
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args(argv)
    if not args.fbx.is_file():
        raise FileNotFoundError(args.fbx)

    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.fbx(filepath=str(args.fbx.resolve()), automatic_bone_orientation=False)
    armatures = [o for o in bpy.context.scene.objects if o.type == "ARMATURE"]
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    errors = []
    if len(armatures) != 1:
        errors.append(f"Expected one native MHR armature, found {len(armatures)}")
    if not meshes:
        errors.append("No skinned MHR meshes imported")
    rig = armatures[0] if len(armatures) == 1 else None
    source_hierarchy = {}
    source_weight_stats = []
    if rig:
        source_hierarchy = {b.name: (b.parent.name if b.parent else None) for b in rig.data.bones}
        count = len(rig.data.bones)
        if count != EXPECTED_BONES:
            errors.append(f"Expected exactly {EXPECTED_BONES} bones, found {count}")
        roots = [b.name for b in rig.data.bones if b.parent is None]
        if len(roots) != 1:
            errors.append(f"Expected one root, found {roots}")
        cycles = []
        for bone in rig.data.bones:
            seen, current = set(), bone
            while current:
                if current.name in seen:
                    cycles.append(bone.name)
                    break
                seen.add(current.name)
                current = current.parent
        if cycles:
            errors.append(f"Bone hierarchy cycles: {sorted(set(cycles))}")
        for mesh in meshes:
            arm_mods = [m for m in mesh.modifiers if m.type == "ARMATURE"]
            if not any(m.object == rig for m in arm_mods):
                errors.append(f"{mesh.name}: missing armature modifier targeting native MHR rig")
            missing = sorted({g.name for g in mesh.vertex_groups if g.name not in rig.data.bones})
            if missing:
                errors.append(f"{mesh.name}: vertex groups without MHR bones: {missing[:20]}")
            group_indices = {group.index for group in mesh.vertex_groups if group.name in rig.data.bones}
            weighted_vertices = 0
            max_influences = 0
            for vertex in mesh.data.vertices:
                influences = [assignment for assignment in vertex.groups
                              if assignment.group in group_indices and assignment.weight > 0.0]
                if influences:
                    weighted_vertices += 1
                    max_influences = max(max_influences, len(influences))
            source_weight_stats.append({
                "mesh": mesh.name,
                "vertex_count": len(mesh.data.vertices),
                "weighted_vertex_count": weighted_vertices,
                "max_influences_per_vertex": max_influences,
            })
            if weighted_vertices == 0:
                errors.append(f"{mesh.name}: no vertices have non-zero weights to native MHR bones")
    report = {
        "schema_version": 1,
        "status": "FAIL" if errors else "PASS",
        "canonical_rig": "Meta MHR LOD0",
        "expected_bones": EXPECTED_BONES,
        "actual_bones": len(rig.data.bones) if rig else 0,
        "root_bones": [b.name for b in rig.data.bones if b.parent is None] if rig else [],
        "mesh_count": len(meshes),
        "source_skin_weight_stats": source_weight_stats,
        "bone_names": [b.name for b in rig.data.bones] if rig else [],
        "errors": errors,
        "legacy_66_bone_avatar_retargeted": False,
        "notes": [
            "This artifact is the native 126-bone MHR rig and its original skinned LOD0 geometry.",
            "The legacy procedural avatar remains a separate asset until facial geometry and skin weights are safely retargeted.",
            "No MHR bone names, hierarchy, bind pose, mesh weights or source FBX data are modified."
        ]
    }
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    if errors:
        args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        raise SystemExit(json.dumps(report, indent=2))
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    for mesh in meshes:
        mesh.select_set(True)
    bpy.context.view_layer.objects.active = rig
    # FBX importers may represent armature display shapes as mesh objects.
    # The glTF exporter follows those references and can export an unskinned
    # helper (for example "Icosphere") as a second mesh. These are viewport
    # visualization objects, not avatar geometry, so detach them for export.
    detached_custom_shapes = []
    helper_objects = {}
    for pose_bone in rig.pose.bones:
        shape = pose_bone.custom_shape
        if shape is not None:
            detached_custom_shapes.append({"bone": pose_bone.name, "object": shape.name})
            helper_objects[shape.name] = shape
            pose_bone.custom_shape = None
    # Clearing the custom_shape pointer alone is insufficient for the glTF
    # exporter: FBX-created display meshes can remain linked to the armature
    # and be emitted as unskinned avatar geometry. Remove only those helper
    # objects from this disposable import scene; original MHR body meshes and
    # source FBX on disk are untouched.
    removed_helpers = []
    for name, helper in helper_objects.items():
        if helper not in meshes and helper.name in bpy.data.objects:
            removed_helpers.append(name)
            bpy.data.objects.remove(helper, do_unlink=True)

    # Some FBX import paths create auxiliary objects that are not exposed as
    # pose-bone custom_shape references. The glTF exporter can still traverse
    # those objects through armature/parent relationships even when they are
    # not selected. This export is deliberately limited to the exact source
    # armature and the source skinned body meshes captured above.
    keep_objects = {rig, *meshes}
    removed_non_avatar_objects = []
    for obj in list(bpy.data.objects):
        if obj not in keep_objects:
            removed_non_avatar_objects.append({
                "name": obj.name,
                "type": obj.type,
                "data": obj.data.name if obj.data else None,
            })
            bpy.data.objects.remove(obj, do_unlink=True)

    bpy.context.view_layer.update()
    remaining_objects = sorted(
        ({"name": obj.name, "type": obj.type} for obj in bpy.data.objects),
        key=lambda item: (item["type"], item["name"]),
    )
    if {obj.name for obj in bpy.data.objects} != {obj.name for obj in keep_objects}:
        raise RuntimeError("Unexpected Blender objects remain before canonical MHR export")
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    for mesh in meshes:
        mesh.select_set(True)
    bpy.context.view_layer.objects.active = rig
    report["excluded_armature_custom_shapes"] = detached_custom_shapes
    report["removed_armature_display_helpers"] = removed_helpers
    report["removed_non_avatar_objects"] = removed_non_avatar_objects
    report["remaining_pre_export_objects"] = remaining_objects
    report["selected_export_objects"] = sorted([rig.name] + [mesh.name for mesh in meshes])
    bpy.ops.export_scene.gltf(
        filepath=str(args.output.resolve()), export_format="GLB",
        use_selection=True, export_skins=True, export_morph=True,
        export_animations=True, export_apply=False,
        export_all_influences=True, export_influence_nb=8
    )
    report["glb_export_all_influences"] = True
    report["glb_export_influence_limit"] = 8
    # Validate the actual GLB payload, not Blender's re-imported scene.
    # Blender's glTF importer may synthesize an Icosphere display helper for
    # armature visualization; that helper is not present in the GLB payload.
    import struct

    glb_bytes = args.output.read_bytes()
    if len(glb_bytes) < 20:
        raise RuntimeError("Exported GLB is truncated")
    magic, version, declared_length = struct.unpack_from("<4sII", glb_bytes, 0)
    if magic != b"glTF" or version != 2 or declared_length != len(glb_bytes):
        raise RuntimeError("Exported file is not a valid GLB 2.0 container")

    glb_json = None
    binary_chunk = b""
    glb_chunks = []
    offset = 12
    while offset < len(glb_bytes):
        if offset + 8 > len(glb_bytes):
            raise RuntimeError("Truncated GLB chunk header")
        chunk_length, chunk_type = struct.unpack_from("<II", glb_bytes, offset)
        offset += 8
        chunk_end = offset + chunk_length
        if chunk_end > len(glb_bytes):
            raise RuntimeError("GLB chunk extends beyond container length")
        chunk = glb_bytes[offset:chunk_end]
        offset = chunk_end
        glb_chunks.append((chunk_type, chunk))
        if chunk_type == 0x4E4F534A:
            if glb_json is not None:
                raise RuntimeError("GLB contains multiple JSON chunks")
            glb_json = json.loads(chunk.rstrip(b" \\t\\r\\n\\0").decode("utf-8"))
        elif chunk_type == 0x004E4942:
            binary_chunk = chunk
    if glb_json is None:
        raise RuntimeError("GLB has no JSON chunk")

    # Attach human-readable labels as glTF node extras. Canonical MHR names,
    # joint order, hierarchy, bind pose and skin weights remain untouched.
    catalog_path = Path(__file__).resolve().parents[1] / "assets/mhr_126_bone_catalog_ru.json"
    catalog = json.loads(catalog_path.read_text(encoding="utf-8"))
    catalog_bones = catalog.get("bones", [])
    labels_by_name = {item.get("name"): item for item in catalog_bones}
    if len(catalog_bones) != EXPECTED_BONES or len(labels_by_name) != EXPECTED_BONES:
        raise RuntimeError("MHR display-label catalog must contain exactly 126 unique canonical bone names")
    if any(not item.get("name_en", "").strip() or not item.get("name_ru", "").strip() for item in catalog_bones):
        raise RuntimeError("Every MHR bone must have non-empty English and Russian display labels")
    label_skins = glb_json.get("skins", [])
    if len(label_skins) != 1:
        raise RuntimeError(f"Expected one skin before label embedding, found {len(label_skins)}")
    label_nodes = glb_json.get("nodes", [])
    label_joint_indices = label_skins[0].get("joints", [])
    exported_joint_names = [
        label_nodes[index].get("name") for index in label_joint_indices
        if isinstance(index, int) and 0 <= index < len(label_nodes)
    ]
    if len(exported_joint_names) != EXPECTED_BONES or set(exported_joint_names) != set(labels_by_name):
        missing = sorted(set(labels_by_name) - set(exported_joint_names))
        unexpected = sorted(set(exported_joint_names) - set(labels_by_name))
        raise RuntimeError(f"MHR label catalog does not exactly match exported joints: missing={missing}, unexpected={unexpected}")
    for joint_index in label_joint_indices:
        node = label_nodes[joint_index]
        label = labels_by_name[node["name"]]
        extras = node.setdefault("extras", {})
        extras["automindai_bone_label"] = {
            "name_en": label["name_en"],
            "name_ru": label["name_ru"],
            "side": label["side"],
            "region": label["region"],
            "role": label["role"],
        }
    # Rewrite only the GLB JSON chunk; preserve all binary and other chunks.
    patched_json = json.dumps(glb_json, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    patched_json += b" " * ((-len(patched_json)) % 4)
    rebuilt_chunks = []
    for chunk_type, chunk in glb_chunks:
        if chunk_type == 0x4E4F534A:
            chunk = patched_json
        rebuilt_chunks.append(struct.pack("<II", len(chunk), chunk_type) + chunk)
    rebuilt_glb = b"glTF" + struct.pack("<II", 2, 12 + sum(map(len, rebuilt_chunks))) + b"".join(rebuilt_chunks)
    args.output.write_bytes(rebuilt_glb)
    report["bone_label_catalog"] = str(catalog_path)
    report["bone_label_coverage"] = len(label_joint_indices)
    report["bone_labels_embedded_as_extras"] = True
    report["canonical_bone_names_preserved"] = True

    glb_nodes = glb_json.get("nodes", [])
    glb_meshes = glb_json.get("meshes", [])
    glb_skins = glb_json.get("skins", [])
    mesh_node_pairs = [
        (node_index, node.get("mesh"))
        for node_index, node in enumerate(glb_nodes)
        if "mesh" in node
    ]
    report["exported_glb_mesh_count"] = len(glb_meshes)
    report["exported_glb_mesh_node_count"] = len(mesh_node_pairs)
    report["exported_glb_mesh_names"] = [mesh.get("name", "") for mesh in glb_meshes]
    report["exported_glb_armature_count"] = len(glb_skins)

    if len(glb_meshes) != len(meshes) or len(mesh_node_pairs) != len(meshes):
        report["status"] = "FAIL"
        report["errors"].append(
            f"Exported GLB mesh count changed: source={len(meshes)}, "
            f"glb_meshes={len(glb_meshes)}, mesh_nodes={len(mesh_node_pairs)}"
        )
    if len(glb_skins) != 1:
        report["status"] = "FAIL"
        report["errors"].append(
            f"Exported GLB must contain one skin for the native MHR rig; found {len(glb_skins)}"
        )

    exported_hierarchy = {}
    if len(glb_skins) == 1:
        skin = glb_skins[0]
        joint_indices = skin.get("joints", [])
        joint_set = set(joint_indices)
        node_parents = {}
        for parent_index, node in enumerate(glb_nodes):
            for child_index in node.get("children", []):
                node_parents[child_index] = parent_index
        for joint_index in joint_indices:
            if not isinstance(joint_index, int) or joint_index < 0 or joint_index >= len(glb_nodes):
                report["errors"].append(f"GLB skin contains invalid joint node index: {joint_index!r}")
                report["status"] = "FAIL"
                continue
            node = glb_nodes[joint_index]
            name = node.get("name")
            parent_index = node_parents.get(joint_index)
            parent_name = (
                glb_nodes[parent_index].get("name")
                if parent_index in joint_set else None
            )
            if not name:
                report["errors"].append(f"GLB joint node {joint_index} has no name")
                report["status"] = "FAIL"
            else:
                exported_hierarchy[name] = parent_name
        if len(joint_indices) != EXPECTED_BONES:
            report["errors"].append(
                f"Exported GLB skin must reference {EXPECTED_BONES} joints; found {len(joint_indices)}"
            )
            report["status"] = "FAIL"

    report["exported_hierarchy_matches_source"] = exported_hierarchy == source_hierarchy
    if exported_hierarchy != source_hierarchy:
        missing_bones = sorted(set(source_hierarchy) - set(exported_hierarchy))
        extra_bones = sorted(set(exported_hierarchy) - set(source_hierarchy))
        changed_parents = sorted(
            name for name in set(source_hierarchy) & set(exported_hierarchy)
            if source_hierarchy[name] != exported_hierarchy[name]
        )
        report["errors"].append(
            f"Exported hierarchy mismatch: missing={missing_bones[:20]}, "
            f"extra={extra_bones[:20]}, changed_parents={changed_parents[:20]}"
        )
        report["status"] = "FAIL"

    exported_weight_stats = []
    if len(glb_meshes) == 1 and len(mesh_node_pairs) == 1 and len(glb_skins) == 1:
        primitive_stats = []
        for primitive_index, primitive in enumerate(glb_meshes[0].get("primitives", [])):
            attributes = primitive.get("attributes", {})
            position_accessor_index = attributes.get("POSITION")
            joints_accessor_index = attributes.get("JOINTS_0")
            weights_accessor_index = attributes.get("WEIGHTS_0")
            if joints_accessor_index is None or weights_accessor_index is None:
                report["errors"].append(
                    f"GLB primitive {primitive_index}: missing JOINTS_0 or WEIGHTS_0 skin attributes"
                )
                report["status"] = "FAIL"
                continue
            try:
                position_accessor = glb_json["accessors"][position_accessor_index]
                joints_accessor = glb_json["accessors"][joints_accessor_index]
                weights_accessor = glb_json["accessors"][weights_accessor_index]
                vertex_count = position_accessor["count"]
                if joints_accessor["count"] != vertex_count or weights_accessor["count"] != vertex_count:
                    raise ValueError("POSITION, JOINTS_0 and WEIGHTS_0 accessor counts differ")
                if joints_accessor.get("type") != "VEC4" or weights_accessor.get("type") != "VEC4":
                    raise ValueError("JOINTS_0 and WEIGHTS_0 must be VEC4 accessors")
                if weights_accessor.get("componentType") != 5126:
                    raise ValueError("WEIGHTS_0 must use FLOAT components")
                weights_view = glb_json["bufferViews"][weights_accessor["bufferView"]]
                component_size = 4
                stride = weights_view.get("byteStride", 4 * component_size)
                base = weights_view.get("byteOffset", 0) + weights_accessor.get("byteOffset", 0)
                weighted_vertices = 0
                for vertex_index in range(vertex_count):
                    values = struct.unpack_from("<4f", binary_chunk, base + vertex_index * stride)
                    if any(value > 0.0 for value in values):
                        weighted_vertices += 1
                primitive_stats.append({
                    "primitive": primitive_index,
                    "vertex_count": vertex_count,
                    "weighted_vertex_count": weighted_vertices,
                })
                if weighted_vertices == 0:
                    report["errors"].append(
                        f"GLB primitive {primitive_index}: no non-zero skin weights"
                    )
                    report["status"] = "FAIL"
            except (KeyError, IndexError, TypeError, ValueError, struct.error) as exc:
                report["errors"].append(
                    f"GLB primitive {primitive_index}: invalid skin accessor data: {exc}"
                )
                report["status"] = "FAIL"
        exported_weight_stats = primitive_stats
    report["exported_skin_weight_stats"] = exported_weight_stats
    report["exported_glb_bone_count"] = len(glb_skins[0].get("joints", [])) if len(glb_skins) == 1 else 0
    report["blender_reimport_scene_mesh_count"] = None
    report["validation_method"] = "direct GLB 2.0 JSON and binary accessor inspection"
    if report["exported_glb_bone_count"] != EXPECTED_BONES:
        report["status"] = "FAIL"
        report["errors"].append(
            f"Exported GLB must contain {EXPECTED_BONES} joints; "
            f"found {report['exported_glb_bone_count']}"
        )
    args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    if report["status"] != "PASS":
        raise SystemExit(2)

if __name__ == "__main__":
    main()
