"""Provisionally attach the owner's two STL skull meshes to immutable Meta MHR-126 bones.

This creates bone parenting only. It does NOT calibrate anatomy, locate the TMJ,
create a hinge constraint, weld meshes, transfer weights, or modify the MHR rig.
Run with Blender 4.2+ in background mode against a disposable copy of a scene
containing the canonical MHR-126 armature.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Matrix

EXPECTED_JOINTS = 126
CRANIUM_BONE = "c_head"
MANDIBLE_BONE = "c_jaw"
CRANIUM_SHA256 = "45062e731484a25ce2811dc0a9dd54a7daf15af2a78d2e0573516b8d71d3d647"
MANDIBLE_SHA256 = "97288a0372c82f3d88e417a31dbdf998265ca838924d7b5683e19bd7858e3bc4"


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def require(condition: bool, message: str) -> None:
    if not condition:
        raise RuntimeError(message)


def find_mhr_armature():
    candidates = [
        obj for obj in bpy.context.scene.objects
        if obj.type == "ARMATURE" and len(obj.data.bones) == EXPECTED_JOINTS
        and obj.data.bones.get(CRANIUM_BONE) is not None
        and obj.data.bones.get(MANDIBLE_BONE) is not None
    ]
    require(len(candidates) == 1,
            f"Expected exactly one MHR-126 armature with c_head/c_jaw; found {len(candidates)}")
    rig = candidates[0]
    jaw_parent = rig.data.bones[MANDIBLE_BONE].parent
    require(jaw_parent is not None and jaw_parent.name == CRANIUM_BONE,
            "MHR hierarchy contract failed: c_jaw must be a child of c_head")
    return rig


def import_stl(path: Path, object_name: str):
    before = {obj.as_pointer() for obj in bpy.context.scene.objects}
    if hasattr(bpy.ops.wm, "stl_import"):
        bpy.ops.wm.stl_import(filepath=str(path))
    elif hasattr(bpy.ops.import_mesh, "stl"):
        bpy.ops.import_mesh.stl(filepath=str(path))
    else:
        raise RuntimeError("Blender STL importer is unavailable")
    added = [obj for obj in bpy.context.scene.objects
             if obj.as_pointer() not in before and obj.type == "MESH"]
    require(len(added) == 1, f"Expected one mesh from {path.name}; found {len(added)}")
    obj = added[0]
    require(len(obj.data.vertices) > 0 and len(obj.data.polygons) > 0,
            f"Imported mesh is empty: {path.name}")
    obj.name = object_name
    obj.data.name = object_name + "_Mesh"
    return obj


def attach_to_bone_keep_world(obj, rig, bone_name):
    """Bone-parent an object while preserving its exact pre-parent world matrix."""
    require(rig.data.bones.get(bone_name) is not None, f"Missing target bone: {bone_name}")
    world_before = obj.matrix_world.copy()
    obj.parent = rig
    obj.parent_type = "BONE"
    obj.parent_bone = bone_name
    # Assigning matrix_world after parenting lets Blender derive the local basis
    # and preserves the imported source-space placement without guessing offsets.
    obj.matrix_world = world_before
    # Force dependency-graph evaluation before reading the resulting world matrix.
    bpy.context.view_layer.update()
    delta = max(
        abs(float(obj.matrix_world[row][col] - world_before[row][col]))
        for row in range(4) for col in range(4)
    )
    require(math.isfinite(delta) and delta <= 1e-6,
            f"World transform changed while parenting {obj.name}: max delta {delta}")
    return delta


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cranium-stl", type=Path, required=True)
    parser.add_argument("--mandible-stl", type=Path, required=True)
    parser.add_argument("--output-blend", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--expected-cranium-sha256", default=CRANIUM_SHA256)
    parser.add_argument("--expected-mandible-sha256", default=MANDIBLE_SHA256)
    args = parser.parse_args(argv)

    for path in (args.cranium_stl, args.mandible_stl):
        require(path.is_file(), f"Input STL not found: {path}")
    require(args.cranium_stl.resolve() != args.mandible_stl.resolve(),
            "Cranium and mandible must be separate source files")
    require(args.output_blend.resolve() != args.cranium_stl.resolve()
            and args.output_blend.resolve() != args.mandible_stl.resolve(),
            "Output must not overwrite an STL source")

    actual_hashes = {
        "cranium": sha256(args.cranium_stl),
        "mandible": sha256(args.mandible_stl),
    }
    require(actual_hashes["cranium"] == args.expected_cranium_sha256,
            "Cranium STL SHA-256 does not match the pinned user source")
    require(actual_hashes["mandible"] == args.expected_mandible_sha256,
            "Mandible STL SHA-256 does not match the pinned user source")

    rig = find_mhr_armature()
    body_meshes = [obj for obj in bpy.context.scene.objects
                   if obj.type == "MESH" and obj.parent != rig]
    before_bones = [(bone.name, bone.parent.name if bone.parent else None,
                     tuple(tuple(float(v) for v in row) for row in bone.matrix_local))
                    for bone in sorted(rig.data.bones, key=lambda item: item.name)]
    before_body = {
        obj.name: {
            "vertices": len(obj.data.vertices),
            "polygons": len(obj.data.polygons),
            "groups": [(group.name, group.index) for group in obj.vertex_groups],
            "weights": [
                [(item.group, float(item.weight).hex()) for item in vertex.groups]
                for vertex in obj.data.vertices
            ],
        }
        for obj in body_meshes
    }

    cranium = import_stl(args.cranium_stl, "USER_STL_Cranium_Maxilla")
    mandible = import_stl(args.mandible_stl, "USER_STL_Mandible")
    require(cranium != mandible and cranium.data != mandible.data,
            "Cranium and mandible must remain distinct mesh datablocks")

    # Preserve imported source transforms. No unit conversion, registration,
    # centering, rescaling, remeshing, welding, or vertex-weight transfer here.
    cranium_delta = attach_to_bone_keep_world(cranium, rig, CRANIUM_BONE)
    mandible_delta = attach_to_bone_keep_world(mandible, rig, MANDIBLE_BONE)

    after_bones = [(bone.name, bone.parent.name if bone.parent else None,
                    tuple(tuple(float(v) for v in row) for row in bone.matrix_local))
                   for bone in sorted(rig.data.bones, key=lambda item: item.name)]
    require(before_bones == after_bones, "MHR joint hierarchy/rest matrices changed")
    for obj in body_meshes:
        current = {
            "vertices": len(obj.data.vertices),
            "polygons": len(obj.data.polygons),
            "groups": [(group.name, group.index) for group in obj.vertex_groups],
            "weights": [
                [(item.group, float(item.weight).hex()) for item in vertex.groups]
                for vertex in obj.data.vertices
            ],
        }
        require(current == before_body[obj.name],
                f"Existing MHR body geometry/weights changed: {obj.name}")

    report = {
        "schema_version": 1,
        "status": "PROVISIONAL_BONE_PARENTED_NOT_ANATOMICALLY_CALIBRATED",
        "blender_version": bpy.app.version_string,
        "source_files": {
            "cranium": {"path": args.cranium_stl.name, "sha256": actual_hashes["cranium"],
                        "vertices": len(cranium.data.vertices), "polygons": len(cranium.data.polygons)},
            "mandible": {"path": args.mandible_stl.name, "sha256": actual_hashes["mandible"],
                         "vertices": len(mandible.data.vertices), "polygons": len(mandible.data.polygons)},
        },
        "target_rig": {"armature": rig.name, "joint_count": len(rig.data.bones),
                       "immutable_contract": "PASS"},
        "attachments": {
            "cranium": {"object": cranium.name, "parent_type": cranium.parent_type,
                        "parent_bone": cranium.parent_bone, "world_transform_preserved": cranium_delta <= 1e-6},
            "mandible": {"object": mandible.name, "parent_type": mandible.parent_type,
                         "parent_bone": mandible.parent_bone, "world_transform_preserved": mandible_delta <= 1e-6},
        },
        "protection_checks": {
            "mhr_bone_hierarchy_unchanged": True,
            "existing_body_geometry_unchanged": True,
            "existing_body_vertex_groups_and_weights_unchanged": True,
            "source_stl_files_unchanged": True,
            "meshes_separate": cranium.data != mandible.data,
            "meshes_welded": False,
            "skin_weights_transferred": False,
        },
        "calibration": {
            "status": "DEFERRED_BY_USER_FOR_LATER_AVATAR_IMPROVEMENT",
            "source_units_and_axes": "preserved_as_imported; no conversion applied",
            "anatomical_registration": "NOT_PERFORMED",
            "bilateral_tmj_pivot": "NOT_VALIDATED",
            "jaw_hinge_constraint": "NOT_CREATED",
            "neutral_occlusion": "NOT_VALIDATED",
            "jaw_open_close_motion": "NOT_TESTED",
        },
        "validation": {
            "provisional_bone_parenting": "PASS",
            "mhr_126_immutable_contract": "PASS",
            "body_weights_unchanged": "PASS",
            "anatomical_fit": "PENDING",
            "jaw_articulation": "PENDING",
            "blender_visual_review": "PENDING",
            "ue56_runtime": "SKIPPED_BY_USER",
        },
        "notes": [
            "This is a provisional attachment only; bone parenting does not prove correct TMJ anatomy.",
            "The mandible follows c_jaw, which is a child of c_head in the native MHR hierarchy.",
            "The jaw remains a separate object and is not welded to the cranium.",
            "No scale, translation, rotation, or anatomical pivot was guessed or applied.",
        ],
    }
    args.output_blend.parent.mkdir(parents=True, exist_ok=True)
    args.report.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(args.output_blend.resolve()))
    temp = args.report.with_name(args.report.name + ".tmp")
    temp.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    temp.replace(args.report)
    print(json.dumps({"status": report["status"], "attachments": report["attachments"],
                      "validation": report["validation"]}, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
