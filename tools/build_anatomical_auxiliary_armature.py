#!/usr/bin/env python3
"""Build a separate anatomical auxiliary armature only from reviewed coordinates.

The official Meta MHR armature, mesh, bind pose and skin weights are never edited.
Coordinates are MHR armature-local metres. Missing calibration is a hard block.
"""
from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Quaternion, Vector

EXPECTED_MHR_BONES = 126
REQUIRED_STRUCTURES = {"scapula", "radius", "ulna", "fibula"}
REQUIRED_SIDES = {"left", "right"}


def finite_vector(value, length, label):
    if not isinstance(value, list) or len(value) != length:
        raise ValueError(f"{label}: expected a list of {length} finite numbers")
    result = [float(item) for item in value]
    if not all(math.isfinite(item) for item in result):
        raise ValueError(f"{label}: non-finite coordinate")
    return result


def validate_layer(layer):
    frame_missing = layer.get("coordinate_frame_status") != "VERIFIED"
    bones = layer.get("bones", [])
    if len(bones) != 8:
        raise ValueError(f"Expected 8 auxiliary records, got {len(bones)}")
    if {b.get("anatomical_structure") for b in bones} != REQUIRED_STRUCTURES:
        raise ValueError("Auxiliary structure set is incomplete")
    for structure in REQUIRED_STRUCTURES:
        pair = [b for b in bones if b.get("anatomical_structure") == structure]
        if len(pair) != 2 or {b.get("side") for b in pair} != REQUIRED_SIDES:
            raise ValueError(f"{structure}: expected exactly one left and one right record")
    missing = ["coordinate_frame_status"] if frame_missing else []
    for row in bones:
        if row.get("review_status") != "VERIFIED":
            missing.append(f"{row.get('id', '<unknown>')}.review_status")
    for bone in bones:
        for field in ("joint_center_local_m","head_local_m","tail_local_m","orientation_local","source_reference"):
            if bone.get(field) is None:
                missing.append(f"{bone.get('id', '<unknown>')}.{field}")
        source_ref = bone.get("source_reference")
        if isinstance(source_ref, dict):
            for key in ("uri","license","evidence"):
                if not source_ref.get(key):
                    missing.append(f"{bone.get('id', '<unknown>')}.source_reference.{key}")
        else:
            missing.append(f"{bone.get('id', '<unknown>')}.source_reference")
        if bone.get("deformation_enabled") is not False:
            raise ValueError(f"{bone.get('id')}: deformation must remain disabled")
    return missing


def snapshot_source(armature):
    return {
        "bone_names": [bone.name for bone in armature.data.bones],
        "bone_count": len(armature.data.bones),
        "parents": {bone.name: bone.parent.name if bone.parent else None for bone in armature.data.bones},
        "mesh_weights": {
            obj.name: [
                [int(item.group), round(float(item.weight), 8)]
                for vertex in obj.data.vertices
                for item in vertex.groups
            ]
            for obj in bpy.context.scene.objects
            if obj.type == "MESH" and any(mod.type == "ARMATURE" and mod.object == armature for mod in obj.modifiers)
        },
    }


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser()
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--catalog", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--validate-only", action="store_true")
    args = parser.parse_args(argv)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.report.parent.mkdir(parents=True, exist_ok=True)

    layer = json.loads(args.catalog.read_text(encoding="utf-8"))
    missing = validate_layer(layer)
    report = {
        "schema_version": 1,
        "status": "BLOCKED_UNCALIBRATED" if missing else "CALIBRATED_INPUT_ACCEPTED",
        "canonical_mhr_expected_bones": EXPECTED_MHR_BONES,
        "auxiliary_records": len(layer.get("bones", [])),
        "missing_calibration_fields": missing,
        "generated_auxiliary_bones": 0,
        "source_fbx_modified": False,
        "canonical_rig_modified": False,
        "skin_weights_modified": False,
        "bind_pose_modified": False,
        "deformation_enabled": False,
        "coordinate_frame": layer.get("coordinate_frame"),
        "units": layer.get("units"),
    }
    if missing:
        report["reason"] = "Auxiliary geometry is not generated until every record has reviewed head/tail coordinates, orientation and source reference."
        args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        if args.validate_only:
            print(json.dumps(report))
            return 0
        raise SystemExit("BLOCKED: anatomical auxiliary coordinates are not calibrated; see report")

    if args.validate_only:
        report["reason"] = "All records are populated; validation-only mode does not create geometry."
        args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        print(json.dumps(report))
        return 0

    if not args.fbx.is_file():
        raise FileNotFoundError(args.fbx)
    objects_before=set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(args.fbx.resolve()), use_anim=False)
    armatures = [obj for obj in bpy.context.scene.objects if obj.type == "ARMATURE"]
    if len(armatures) != 1 or len(armatures[0].data.bones) != EXPECTED_MHR_BONES:
        raise RuntimeError("Source FBX must import exactly one canonical MHR-126 armature")
    source = armatures[0]
    before = snapshot_source(source)

    data = bpy.data.armatures.new("AutoMindAI_Anatomical_Auxiliary_Data")
    obj = bpy.data.objects.new("AutoMindAI_Anatomical_Auxiliary_Rig", data)
    bpy.context.scene.collection.objects.link(obj)
    obj.matrix_world = source.matrix_world.copy()
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    source.select_set(False)
    bpy.ops.object.mode_set(mode="EDIT")
    for record in layer["bones"]:
        head = Vector(finite_vector(record["head_local_m"], 3, record["id"] + ".head"))
        tail = Vector(finite_vector(record["tail_local_m"], 3, record["id"] + ".tail"))
        if (tail - head).length <= 1e-5:
            raise ValueError(f"{record['id']}: bone length is zero or implausibly short")
        orientation = finite_vector(record["orientation_local"], 4, record["id"] + ".orientation")
        quat = Quaternion(orientation)
        if abs(quat.magnitude - 1.0) > 1e-3:
            raise ValueError(f"{record['id']}: orientation quaternion must be normalized")
        bone = data.edit_bones.new(record["id"])
        bone.head = head
        bone.tail = tail
        bone.use_deform=False
        # Apply the reviewed local orientation as bone roll around its longitudinal axis.
        direction = (tail - head).normalized()
        desired_z=quat @ Vector((0.0,0.0,1.0))
        desired_y = quat @ Vector((0.0, 1.0, 0.0))
        roll_axis = desired_z - direction * desired_z.dot(direction)
        if roll_axis.length <= 1e-6:
            fallback = quat @ Vector((1.0, 0.0, 0.0))
            roll_axis = fallback - direction * fallback.dot(direction)
        if roll_axis.length <= 1e-6:
            raise ValueError(record['id'] + ': orientation cannot define a stable bone roll')
        bone.align_roll(roll_axis)
    bpy.ops.object.mode_set(mode="OBJECT")

    after = snapshot_source(source)
    if before!=after: raise RuntimeError("Canonical MHR source armature or skin-weight inventory changed during build")
    if set(bpy.data.objects) != objects_before | {obj}:
        raise RuntimeError("Unexpected Blender objects were modified or created during auxiliary build")
    report.update({
        "status": "BUILT_ON_SEPARATE_ARMATURE",
        "generated_auxiliary_bones": len(data.bones),
        "auxiliary_armature": obj.name,
        "source_mhr_bone_count_before": before["bone_count"],
        "source_mhr_bone_count_after": after["bone_count"],
        "source_mhr_unchanged": True,
    })
    bpy.ops.wm.save_as_mainfile(filepath=str(args.out.resolve()))
    args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report))


if __name__ == "__main__":
    main()
