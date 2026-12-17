#!/usr/bin/env python3
"""Build a non-destructive Blender calibration workspace for female soft tissues.

The tool imports the official Meta MHR LOD0 FBX, verifies its native 126-joint
armature, and creates hidden, unplaced calibration locators. It deliberately
creates no anatomical mesh geometry and assigns no guessed coordinates/weights.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import sys
from pathlib import Path

import bpy


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def finite(values) -> bool:
    return all(math.isfinite(float(value)) for value in values)


def find_native_pair(imported):
    armatures = [obj for obj in imported if obj.type == "ARMATURE"]
    meshes = [obj for obj in imported if obj.type == "MESH"]
    if len(armatures) != 1:
        raise RuntimeError(f"Expected exactly one MHR armature, found {len(armatures)}")
    if not meshes:
        raise RuntimeError("The MHR FBX import produced no mesh objects")
    armature = armatures[0]
    attached = [
        mesh for mesh in meshes
        if any(mod.type == "ARMATURE" and mod.object == armature for mod in mesh.modifiers)
    ]
    if not attached:
        raise RuntimeError("No imported mesh is attached to the native MHR armature")
    if len(armature.data.bones) != 126:
        raise RuntimeError(f"Expected native MHR-126 rig, got {len(armature.data.bones)} joints")
    names = [bone.name for bone in armature.data.bones]
    if len(names) != len(set(names)):
        raise RuntimeError("Duplicate joint names in imported MHR rig")
    roots = [bone.name for bone in armature.data.bones if bone.parent is None]
    if len(roots) != 1:
        raise RuntimeError(f"Expected exactly one MHR root, found {roots}")
    known = set(names)
    for mesh in attached:
        missing = sorted(group.name for group in mesh.vertex_groups if group.name not in known)
        if missing:
            raise RuntimeError(f"{mesh.name} has vertex groups without MHR joints: {missing[:10]}")
        for vertex in mesh.data.vertices:
            if not finite(vertex.co):
                raise RuntimeError(f"Non-finite vertex coordinate in {mesh.name}")
            for assignment in vertex.groups:
                if not math.isfinite(float(assignment.weight)) or assignment.weight < 0:
                    raise RuntimeError(f"Invalid skin weight in {mesh.name}")
    return armature, attached


def snapshot_source(armature, meshes):
    joints = []
    for bone in sorted(armature.data.bones, key=lambda item: item.name):
        joints.append({
            "name": bone.name,
            "parent": bone.parent.name if bone.parent else None,
            "matrix": [[float(bone.matrix_local[r][c]).hex() for c in range(4)] for r in range(4)],
        })
    mesh_state = []
    for mesh in sorted(meshes, key=lambda item: item.name):
        weights = []
        for vertex in mesh.data.vertices:
            weights.append([
                (int(item.group), float(item.weight).hex())
                for item in sorted(vertex.groups, key=lambda value: value.group)
            ])
        mesh_state.append({
            "name": mesh.name,
            "matrix": [[float(mesh.matrix_world[r][c]).hex() for c in range(4)] for r in range(4)],
            "vertices": [[float(value).hex() for value in vertex.co] for vertex in mesh.data.vertices],
            "polygons": [list(poly.vertices) for poly in mesh.data.polygons],
            "groups": [group.name for group in mesh.vertex_groups],
            "weights": weights,
            "armature_modifiers": [
                (modifier.name, modifier.object.name if modifier.object else None)
                for modifier in mesh.modifiers if modifier.type == "ARMATURE"
            ],
        })
    payload = json.dumps({"joints": joints, "meshes": mesh_state}, sort_keys=True, separators=(",", ":"))
    return hashlib.sha256(payload.encode("utf-8")).hexdigest()


def create_locator_collection(registry):
    collection_name = "AUTOMINDAI_FEMALE_ANATOMY_CALIBRATION"
    old = bpy.data.collections.get(collection_name)
    if old:
        # Never delete a user's existing calibration work.
        raise RuntimeError(f"Collection {collection_name} already exists; use a clean scene")
    collection = bpy.data.collections.new(collection_name)
    bpy.context.scene.collection.children.link(collection)
    template = []
    for structure in registry["structures"]:
        structure_id = structure["id"]
        locator = bpy.data.objects.new("CAL_" + structure_id, None)
        collection.objects.link(locator)
        locator.empty_display_type = "SPHERE"
        locator.empty_display_size = 0.012
        locator.location = (0.0, 0.0, 0.0)
        locator.hide_render = True
        locator.hide_set(True)
        locator["anatomy_id"] = structure_id
        locator["anatomy_name"] = structure["name"]
        locator["anatomy_layer"] = structure["layer"]
        locator["laterality"] = structure["laterality"]
        locator["source_id"] = structure["source_id"]
        locator["calibration_status"] = "UNPLACED"
        locator["coordinate_policy"] = "NO_GUESSED_POSITION"
        template.append({
            "id": structure_id,
            "name": structure["name"],
            "layer": structure["layer"],
            "laterality": structure["laterality"],
            "source_id": structure["source_id"],
            "status": "UNPLACED",
            "mesh_lod": 0,
            "mesh_object": None,
            "coordinate_frame": None,
            "triangle_index": None,
            "barycentric_coordinates": None,
            "surface_normal": None,
            "local_position_mm": None,
            "reviewer": None,
            "reviewed_at": None,
        })
    return collection, template


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--registry", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    # Blender consumes its own command-line options. Only arguments after the
    # explicit separator belong to this script; direct Python execution remains
    # supported for unit/integration testing.
    argv = sys.argv
    script_args = argv[argv.index('--') + 1:] if '--' in argv else argv[1:]
    args = parser.parse_args(script_args)

    fbx = args.fbx.resolve()
    registry_path = args.registry.resolve()
    out = args.out.resolve()
    if not fbx.is_file():
        raise FileNotFoundError(fbx)
    if not registry_path.is_file():
        raise FileNotFoundError(registry_path)
    registry = json.loads(registry_path.read_text(encoding="utf-8"))
    if registry.get("schema_version") != 1 or registry.get("rig", {}).get("joint_count") != 126:
        raise RuntimeError("Unsupported anatomy registry schema or rig contract")
    if not registry.get("structures"):
        raise RuntimeError("Anatomy registry has no structures")
    ids = [item.get("id") for item in registry["structures"]]
    if any(not value for value in ids) or len(ids) != len(set(ids)):
        raise RuntimeError("Anatomy registry contains missing or duplicate structure IDs")
    source_ids = {item.get("id") for item in registry.get("sources", [])}
    if any(item.get("source_id") not in source_ids for item in registry["structures"]):
        raise RuntimeError("A structure references an unknown anatomical source")

    out.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(fbx), automatic_bone_orientation=False, use_anim=False)
    imported = [obj for obj in bpy.data.objects if obj not in before]
    armature, meshes = find_native_pair(imported)
    source_snapshot_before = snapshot_source(armature, meshes)
    collection, template = create_locator_collection(registry)
    source_snapshot_after = snapshot_source(armature, meshes)
    if source_snapshot_before != source_snapshot_after:
        raise RuntimeError("MHR source rig, mesh geometry, or skin weights changed during workspace creation")

    report = {
        "schema_version": 1,
        "status": "CALIBRATION_WORKSPACE_READY",
        "source_fbx": fbx.name,
        "source_fbx_sha256": sha256_file(fbx),
        "blender_version": bpy.app.version_string,
        "rig": {
            "name": armature.name,
            "joint_count": len(armature.data.bones),
            "root": next(bone.name for bone in armature.data.bones if bone.parent is None),
            "joint_and_bind_snapshot_sha256": source_snapshot_before,
        },
        "meshes": [
            {
                "name": mesh.name,
                "vertices": len(mesh.data.vertices),
                "polygons": len(mesh.data.polygons),
                "vertex_groups": len(mesh.vertex_groups),
            }
            for mesh in meshes
        ],
        "calibration": {
            "structure_count": len(template),
            "placed_count": 0,
            "reviewed_count": 0,
            "geometry_created": False,
            "weights_assigned": False,
            "runtime_deformation_enabled": False,
            "locator_collection": collection.name,
            "template_file": "female_soft_tissue_calibration_template.json",
        },
        "safety": {
            "source_armature_modified": False,
            "source_mesh_modified": False,
            "source_skin_weights_modified": False,
            "unverified_coordinates_written": False,
        },
        "limitations": [
            "All calibration locators are hidden and unplaced; their default origin is not an anatomical coordinate.",
            "No muscle, gland, organ, ligament, skin, or connective-tissue geometry is generated by this workspace tool.",
            "No skin weights, MHR joint mappings, or runtime deformation are created.",
            "Each surface point requires review on the actual native MHR LOD0 mesh before it can be approved.",
        ],
    }
    (out / "female_soft_tissue_calibration_report.json").write_text(
        json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )
    (out / "female_soft_tissue_calibration_template.json").write_text(
        json.dumps({
            "schema_version": 1,
            "asset": registry.get("asset"),
            "source_fbx_sha256": report["source_fbx_sha256"],
            "rig_snapshot_sha256": source_snapshot_before,
            "coordinate_units": "mm",
            "structures": template,
        }, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8",
    )
    bpy.ops.wm.save_as_mainfile(filepath=str(out / "female_soft_tissue_calibration_workspace.blend"))
    print(json.dumps({
        "status": report["status"],
        "joint_count": report["rig"]["joint_count"],
        "mesh_count": len(meshes),
        "structure_count": len(template),
        "source_unchanged": source_snapshot_before == source_snapshot_after,
    }))
    

if __name__ == "__main__":
    main()
