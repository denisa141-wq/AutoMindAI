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
        export_animations=True, export_apply=False
    )
    # Re-import the exported GLB and independently verify the delivered skeleton.
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.gltf(filepath=str(args.output.resolve()))
    exported_rigs = [o for o in bpy.context.scene.objects if o.type == "ARMATURE"]
    exported_count = len(exported_rigs[0].data.bones) if len(exported_rigs) == 1 else 0
    report["exported_glb_armature_count"] = len(exported_rigs)
    exported_meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    report["exported_glb_mesh_count"] = len(exported_meshes)
    if len(exported_meshes) != len(meshes):
        report["status"] = "FAIL"
        report["errors"].append(
            f"Exported GLB mesh count changed: source={len(meshes)}, exported={len(exported_meshes)}"
        )
    exported_hierarchy = (
        {b.name: (b.parent.name if b.parent else None) for b in exported_rigs[0].data.bones}
        if len(exported_rigs) == 1 else {}
    )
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
    if len(exported_rigs) == 1:
        exported_rig = exported_rigs[0]
        for mesh in exported_meshes:
            arm_mods = [m for m in mesh.modifiers if m.type == "ARMATURE"]
            if not any(m.object == exported_rig for m in arm_mods):
                report["errors"].append(
                    f"Exported {mesh.name}: missing armature modifier targeting exported MHR rig"
                )
                report["status"] = "FAIL"
            valid_group_indices = {
                group.index for group in mesh.vertex_groups
                if group.name in exported_rig.data.bones
            }
            weighted_vertices = 0
            for vertex in mesh.data.vertices:
                if any(a.group in valid_group_indices and a.weight > 0.0 for a in vertex.groups):
                    weighted_vertices += 1
            exported_weight_stats.append({
                "mesh": mesh.name,
                "vertex_count": len(mesh.data.vertices),
                "weighted_vertex_count": weighted_vertices,
            })
            if weighted_vertices == 0:
                report["errors"].append(
                    f"Exported {mesh.name}: no non-zero skin weights reference the exported MHR rig"
                )
                report["status"] = "FAIL"
    report["exported_skin_weight_stats"] = exported_weight_stats
    report["exported_glb_bone_count"] = exported_count
    if len(exported_rigs) != 1 or exported_count != EXPECTED_BONES:
        report["status"] = "FAIL"
        report["errors"].append(f"Exported GLB must contain one 126-bone armature; found {len(exported_rigs)} armatures and {exported_count} bones")
    args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    if report["status"] != "PASS":
        raise SystemExit(2)

if __name__ == "__main__":
    main()
