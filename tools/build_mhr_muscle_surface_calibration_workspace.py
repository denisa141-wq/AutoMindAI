#!/usr/bin/env python3
"""Build a non-destructive Blender workspace for manual MHR muscle landmark review.

This tool creates two hidden, unplaced locators per coarse muscle binding
(origin and insertion). It does not infer anatomy, place coordinates, create
muscle geometry, or modify the native MHR rig/mesh/skin weights.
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
    if len(meshes) != 1:
        raise RuntimeError(f"Expected exactly one MHR LOD0 mesh, found {len(meshes)}")

    armature = armatures[0]
    mesh = meshes[0]
    if not any(mod.type == "ARMATURE" and mod.object == armature for mod in mesh.modifiers):
        raise RuntimeError("MHR LOD0 mesh is not attached to the imported native armature")
    if len(armature.data.bones) != 126:
        raise RuntimeError(f"Expected native MHR-126 rig, got {len(armature.data.bones)} joints")

    names = [bone.name for bone in armature.data.bones]
    if len(names) != len(set(names)):
        raise RuntimeError("Duplicate joint names in imported MHR rig")
    roots = [bone.name for bone in armature.data.bones if bone.parent is None]
    if roots != ["root"]:
        raise RuntimeError(f"Expected exactly one native root named root, found {roots}")

    known = set(names)
    missing = sorted(group.name for group in mesh.vertex_groups if group.name not in known)
    if missing:
        raise RuntimeError(f"MHR mesh has vertex groups without native joints: {missing[:10]}")
    for vertex in mesh.data.vertices:
        if not finite(vertex.co):
            raise RuntimeError("Non-finite MHR vertex coordinate")
        for assignment in vertex.groups:
            if not math.isfinite(float(assignment.weight)) or assignment.weight < 0.0:
                raise RuntimeError("Invalid native MHR skin weight")
    return armature, mesh, known


def snapshot_source(armature, mesh):
    joints = [
        {
            "name": bone.name,
            "parent": bone.parent.name if bone.parent else None,
            "matrix": [[float(bone.matrix_local[r][c]).hex() for c in range(4)] for r in range(4)],
        }
        for bone in sorted(armature.data.bones, key=lambda item: item.name)
    ]
    weights = [
        [(int(item.group), float(item.weight).hex())
         for item in sorted(vertex.groups, key=lambda value: value.group)]
        for vertex in mesh.data.vertices
    ]
    mesh_state = {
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
    }
    payload = json.dumps(
        {"joints": joints, "mesh": mesh_state},
        sort_keys=True,
        separators=(",", ":"),
    )
    return hashlib.sha256(payload.encode("utf-8")).hexdigest()


def validate_queue(queue, known_bones):
    if queue.get("schema_version") != 1:
        raise RuntimeError("Unsupported MHR surface calibration queue schema")
    if queue.get("expected_bone_count") != 126:
        raise RuntimeError("Queue does not target the canonical MHR-126 rig")
    entries = queue.get("entries")
    if not isinstance(entries, list) or not entries:
        raise RuntimeError("Calibration queue has no entries")

    ids = [item.get("id") for item in entries if isinstance(item, dict)]
    if len(ids) != len(entries) or any(not value for value in ids):
        raise RuntimeError("Calibration queue contains malformed entries")
    if len(ids) != len(set(ids)):
        raise RuntimeError("Calibration queue contains duplicate IDs")

    for item in entries:
        bones = item.get("segment_bones")
        if not isinstance(bones, list) or not bones:
            raise RuntimeError(f"{item['id']}: missing coarse segment references")
        missing = sorted(set(bones) - known_bones)
        if missing:
            raise RuntimeError(f"{item['id']}: unknown MHR segment bones: {missing}")
        for field in ("anatomical_origin", "anatomical_insertion",
                      "origin_surface_point", "insertion_surface_point"):
            if item.get(field) is not None:
                raise RuntimeError(
                    f"{item['id']}: queue already contains {field}; "
                    "review existing calibration before rebuilding"
                )
    return entries


def empty_surface_record():
    return {
        "mesh_object": None,
        "coordinate_frame": None,
        "triangle_index": None,
        "barycentric_coordinates": None,
        "surface_normal": None,
        "mesh_local_position_mm": None,
        "world_position_mm": None,
        "projection_distance_mm": None,
        "confidence": None,
        "source_reference": None,
        "reviewer": None,
        "reviewed_at": None,
        "status": "UNPLACED",
    }


def create_workspace(entries, armature, mesh):
    collection_name = "AUTOMINDAI_MHR_MUSCLE_SURFACE_CALIBRATION"
    if bpy.data.collections.get(collection_name):
        raise RuntimeError(
            f"Collection {collection_name} already exists; use a clean disposable scene"
        )
    collection = bpy.data.collections.new(collection_name)
    bpy.context.scene.collection.children.link(collection)

    template_entries = []
    for item in entries:
        points = {}
        for attachment in ("origin", "insertion"):
            locator = bpy.data.objects.new(
                f"CAL_{item['id']}_{attachment.upper()}", None
            )
            collection.objects.link(locator)
            locator.empty_display_type = "SPHERE"
            locator.empty_display_size = 0.008
            locator.location = (0.0, 0.0, 0.0)
            locator.hide_render = True
            locator.hide_set(True)
            locator["anatomy_id"] = item["id"]
            locator["laterality"] = item.get("side", "unknown")
            locator["attachment_kind"] = attachment
            locator["coarse_segment_bones"] = json.dumps(item["segment_bones"])
            locator["calibration_status"] = "UNPLACED"
            locator["coordinate_policy"] = "NO_GUESSED_POSITION"
            points[attachment] = empty_surface_record()

        template_entries.append({
            "id": item["id"],
            "side": item.get("side"),
            "segment_bones": list(item["segment_bones"]),
            "anatomical_origin": item.get("anatomical_origin"),
            "anatomical_insertion": item.get("anatomical_insertion"),
            "origin": points["origin"],
            "insertion": points["insertion"],
        })

    return collection, template_entries


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--queue", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    argv = sys.argv
    script_args = argv[argv.index("--") + 1:] if "--" in argv else argv[1:]
    args = parser.parse_args(script_args)

    fbx = args.fbx.resolve()
    queue_path = args.queue.resolve()
    out = args.out.resolve()
    if not fbx.is_file():
        raise FileNotFoundError(fbx)
    if not queue_path.is_file():
        raise FileNotFoundError(queue_path)

    queue = json.loads(queue_path.read_text(encoding="utf-8"))
    out.mkdir(parents=True, exist_ok=True)

    # This command is intended for a fresh background Blender process.
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(
        filepath=str(fbx),
        automatic_bone_orientation=False,
        use_anim=False,
    )
    imported = [obj for obj in bpy.data.objects if obj not in before]
    armature, mesh, known_bones = find_native_pair(imported)
    entries = validate_queue(queue, known_bones)

    snapshot_before = snapshot_source(armature, mesh)
    collection, template_entries = create_workspace(entries, armature, mesh)
    snapshot_after = snapshot_source(armature, mesh)
    if snapshot_before != snapshot_after:
        raise RuntimeError(
            "MHR source armature, bind transforms, mesh geometry, or Skin Weights changed"
        )

    template = {
        "schema_version": 1,
        "rig": "Meta MHR v1.0.1 LOD0",
        "source_fbx_sha256": sha256_file(fbx),
        "coordinate_units": "mm",
        "coordinate_frame_policy": (
            "Record both mesh-local and world coordinates after manual surface review; "
            "never treat locator origin as an anatomical point."
        ),
        "status": "UNPLACED_REVIEW_TEMPLATE",
        "runtime_deformation_enabled": False,
        "entries": template_entries,
    }
    template_path = out / "mhr_126_muscle_surface_calibration_template.json"
    template_path.write_text(
        json.dumps(template, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8",
    )

    report = {
        "schema_version": 1,
        "status": "CALIBRATION_WORKSPACE_READY",
        "source_fbx": fbx.name,
        "source_fbx_sha256": template["source_fbx_sha256"],
        "blender_version": bpy.app.version_string,
        "rig": {
            "name": armature.name,
            "joint_count": len(armature.data.bones),
            "root": "root",
            "joint_bind_mesh_snapshot_sha256": snapshot_before,
        },
        "mesh": {
            "name": mesh.name,
            "vertices": len(mesh.data.vertices),
            "polygons": len(mesh.data.polygons),
            "vertex_groups": len(mesh.vertex_groups),
        },
        "calibration": {
            "coarse_binding_count": len(entries),
            "locator_count": len(entries) * 2,
            "placed_attachment_count": 0,
            "reviewed_attachment_count": 0,
            "geometry_created": False,
            "skin_weights_assigned": False,
            "runtime_deformation_enabled": False,
            "locator_collection": collection.name,
            "template_file": template_path.name,
        },
        "safety": {
            "source_armature_modified": False,
            "source_bind_pose_modified": False,
            "source_mesh_modified": False,
            "source_skin_weights_modified": False,
            "unverified_coordinates_written": False,
        },
        "limitations": [
            "The 26 entries are coarse segment coverage, not anatomical attachment definitions.",
            "All 52 locators are hidden and unplaced; their default origin is not a landmark.",
            "No archived 134-muscle/126-tendon source definitions are inferred or recreated.",
            "No muscle/tendon geometry, surface masks, skin weights or runtime deformation are created.",
            "Each attachment requires source-level anatomical review and manual placement on native LOD0.",
        ],
    }
    report_path = out / "mhr_126_muscle_surface_calibration_report.json"
    report_path.write_text(
        json.dumps(report, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8",
    )

    bpy.ops.wm.save_as_mainfile(
        filepath=str(out / "mhr_126_muscle_surface_calibration_workspace.blend")
    )
    print("MHR_MUSCLE_SURFACE_CALIBRATION_WORKSPACE_READY")
    print(f"coarse_bindings={len(entries)}")
    print(f"locators={len(entries) * 2}")
    print(f"source_snapshot_sha256={snapshot_before}")


if __name__ == "__main__":
    main()
