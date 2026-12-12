#!/usr/bin/env python3
"""Validate AutoMindAI avatar landmark placement and rig orientation in Blender.

Run:
  blender --background --python tools/validate_avatar_geometry.py -- --asset assets/automindai_assistant_female.glb
The check validates named object world-space origins and rig bindings. It is not
a substitute for rendered deformation review or vertex-level anatomical QA.
"""
from __future__ import annotations

import argparse
import math
import sys
from pathlib import Path
from typing import Mapping, Sequence

Point = Sequence[float]
REQUIRED_LANDMARKS = (
    "Face_Morphs", "FaceLower_Morphs", "EyeWhite.L", "EyeWhite.R",
    "BrownIris.L", "BrownIris.R",
    "UpperEyelid.L", "UpperEyelid.R", "LowerEyelid.L", "LowerEyelid.R",
    "NoseBridge_Morphs", "NoseTip_Morphs", "UpperLip", "LowerLip",
    "Jaw_Morphs", "Philtrum_Morphs", "Cheek_Morphs.L", "Cheek_Morphs.R",
    "Neck mesh", "HairCap", "LongHair.L", "LongHair.R",
    "AM_L_Eyebrow_Groom", "AM_R_Eyebrow_Groom",
)
REQUIRED_BONES = (
    "Root", "Head", "Eye.L", "Eye.R",
    "Hair.Front.01", "Hair.Front.02", "Hair.Side.L.01", "Hair.Side.R.01",
)
EXPECTED_BINDINGS = {
    "Face_Morphs": "Head",
    "FaceLower_Morphs": "Head",
    "EyeWhite.L": "Eye.L", "BrownIris.L": "Eye.L", "Pupil.L": "Eye.L",
    "EyeWhite.R": "Eye.R", "BrownIris.R": "Eye.R", "Pupil.R": "Eye.R",
    "HairCap": "Head",
    "FrontFringe": "Hair.Front.01",
    "FrontLock02": "Hair.Front.02",
    "LongHair.L": "Hair.Side.L.01",
    "LongHair.R": "Hair.Side.R.01",
    "AM_L_Eyebrow_Groom": "Head",
    "AM_R_Eyebrow_Groom": "Head",
}


def _distance(a: Point, b: Point) -> float:
    return math.sqrt(sum((float(a[i]) - float(b[i])) ** 2 for i in range(3)))


def _dot(a: Point, b: Point) -> float:
    return sum(float(a[i]) * float(b[i]) for i in range(3))


def validate_spatial_contract(
    positions: Mapping[str, Point],
    face_forward: Point,
    face_up: Point,
    bone_parents: Mapping[str, str | None],
    skin_bindings: Mapping[str, str],
) -> list[str]:
    errors: list[str] = []
    for name in REQUIRED_LANDMARKS:
        if name not in positions:
            errors.append(f"Missing spatial landmark object: {name}")
    if errors:
        return errors

    for name in REQUIRED_LANDMARKS:
        point = positions[name]
        if len(point) != 3 or not all(math.isfinite(float(v)) for v in point):
            errors.append(f"Landmark {name} has invalid world position")

    if errors:
        return errors

    face = positions["Face_Morphs"]
    # Blender scene contract: Z is up, and the avatar looks toward negative Y.
    if _dot(face_forward, (0.0, -1.0, 0.0)) < 0.95:
        errors.append("Face orientation is incorrect: local forward must point along world -Y")
    if _dot(face_up, (0.0, 0.0, 1.0)) < 0.95:
        errors.append("Face orientation is incorrect: local up must point along world +Z")

    left_eye, right_eye = positions["EyeWhite.L"], positions["EyeWhite.R"]
    if not (left_eye[0] < face[0] < right_eye[0]):
        errors.append("Eyes are not positioned on opposite sides of the face center")
    if abs(abs(left_eye[0] - face[0]) - abs(right_eye[0] - face[0])) > 0.035:
        errors.append("Left/right eye horizontal placement is not symmetric")
    if abs(left_eye[1] - right_eye[1]) > 0.035 or abs(left_eye[2] - right_eye[2]) > 0.035:
        errors.append("Left/right eye depth or height is not symmetric")
    if abs(left_eye[2] - face[2]) > 0.20 or abs(right_eye[2] - face[2]) > 0.20:
        errors.append("Eye height is outside the expected face region")

    nose_bridge = positions["NoseBridge_Morphs"]
    nose_tip = positions["NoseTip_Morphs"]
    upper_lip, lower_lip = positions["UpperLip"], positions["LowerLip"]
    jaw = positions["Jaw_Morphs"]
    if abs(nose_bridge[0] - face[0]) > 0.05 or abs(nose_tip[0] - face[0]) > 0.05:
        errors.append("Nose center is not aligned with the face center")
    if not (nose_tip[1] < nose_bridge[1] < face[1]):
        errors.append("Nose depth/orientation is inconsistent with the face front")
    if not (left_eye[2] > nose_bridge[2] > nose_tip[2] > upper_lip[2] > lower_lip[2] > jaw[2]):
        errors.append("Facial landmarks are vertically out of order (eyes, nose, lips, jaw)")
    if not (nose_tip[1] < upper_lip[1] - 0.005):
        errors.append("Nose tip is implausibly far behind the upper lip")
    if abs(upper_lip[0] - face[0]) > 0.06 or abs(lower_lip[0] - face[0]) > 0.06:
        errors.append("Lip center is not aligned with the face center")

    left_cheek, right_cheek = positions["Cheek_Morphs.L"], positions["Cheek_Morphs.R"]
    if not (left_cheek[0] < face[0] < right_cheek[0]):
        errors.append("Cheeks are not positioned on opposite sides of the face")
    if abs(abs(left_cheek[0] - face[0]) - abs(right_cheek[0] - face[0])) > 0.05:
        errors.append("Left/right cheek placement is not symmetric")

    hair_cap = positions["HairCap"]
    if not (hair_cap[2] > face[2] and hair_cap[1] > face[1]):
        errors.append("Hair cap must sit above and behind the face")
    left_hair, right_hair = positions["LongHair.L"], positions["LongHair.R"]
    if not (left_hair[0] < face[0] < right_hair[0]):
        errors.append("Long hair sections are not placed on both sides of the head")
    if abs(abs(left_hair[0] - face[0]) - abs(right_hair[0] - face[0])) > 0.06:
        errors.append("Left/right long hair placement is not symmetric")
    if positions["Neck mesh"][2] >= face[2]:
        errors.append("Neck must be below the face")

    expected_parent = {
        "Eye.L": "Head", "Eye.R": "Head",
        "Hair.Front.01": "Head", "Hair.Front.02": "Hair.Front.01",
        "Hair.Side.L.01": "Head", "Hair.Side.R.01": "Head",
    }
    for bone in REQUIRED_BONES:
        if bone not in bone_parents:
            errors.append(f"Missing rig bone: {bone}")

    # Accept both the original single-neck rig and the articulated axial chain.
    # New stage-1 skeletons use Spine_03 -> Neck_01 -> Neck_02 -> Head.
    segmented_chain = any(name in bone_parents for name in ("Neck_01", "Neck_02", "Spine_03"))
    if segmented_chain:
        axial_parent = {
            "Spine_03": "Spine_02",
            "Neck_01": "Spine_03",
            "Neck_02": "Neck_01",
            "Head": "Neck_02",
        }
        for bone in ("Spine_02", "Spine_03", "Neck_01", "Neck_02"):
            if bone not in bone_parents:
                errors.append(f"Missing articulated axial bone: {bone}")
        expected_parent.update(axial_parent)
    else:
        expected_parent.update({"Neck": "Root", "Head": "Neck"})
        if "Neck" not in bone_parents:
            errors.append("Missing rig bone: Neck (legacy single-neck rig)")

    for bone, parent in expected_parent.items():
        if bone in bone_parents and bone_parents[bone] != parent:
            errors.append(f"Incorrect bone hierarchy: {bone} must be parented to {parent}")

    for obj_name, bone_name in EXPECTED_BINDINGS.items():
        if skin_bindings.get(obj_name) != bone_name:
            errors.append(f"Incorrect skin binding: {obj_name} must be weighted to {bone_name}")

    return errors


def _validate_blender_asset(asset: Path) -> list[str]:
    import bpy
    from mathutils import Vector

    if not asset.is_file():
        return [f"Avatar asset does not exist: {asset}"]
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    try:
        bpy.ops.import_scene.gltf(filepath=str(asset))
    except Exception as exc:
        return [f"Could not import GLB into Blender: {exc}"]

    # glTF importers may append "Mesh" to mesh-object names. Normalize names
    # without changing the source asset or relying on object-origin transforms.
    objects = {}
    for obj in bpy.context.scene.objects:
        if obj.type != "MESH":
            continue
        canonical = obj.name[:-4] if obj.name.endswith("Mesh") else obj.name
        objects[canonical] = obj

    def world_bounds_corners(obj):
        return [obj.matrix_world @ Vector(corner) for corner in obj.bound_box]

    positions = {}
    for name in REQUIRED_LANDMARKS:
        obj = objects.get(name)
        if obj is not None:
            corners = world_bounds_corners(obj)
            center = sum(corners, Vector((0.0, 0.0, 0.0))) / len(corners)
            positions[name] = (center.x, center.y, center.z)

    missing = [name for name in REQUIRED_LANDMARKS if name not in positions]
    if missing:
        return [f"Missing spatial landmark mesh after GLB import: {name}" for name in missing]

    # Face_Morphs and FaceLower_Morphs are two separately exported regions
    # of one head mesh. Their union, not the upper region alone, defines the
    # anatomical head center used by eye-height, symmetry and hair checks.
    head_corners = (
        world_bounds_corners(objects["Face_Morphs"])
        + world_bounds_corners(objects["FaceLower_Morphs"])
    )
    head_min = Vector(tuple(min(point[i] for point in head_corners) for i in range(3)))
    head_max = Vector(tuple(max(point[i] for point in head_corners) for i in range(3)))
    face = (head_min + head_max) * 0.5
    positions["Face_Morphs"] = (face.x, face.y, face.z)

    # The iris sits forward of the sclera along the eye's viewing direction.
    # This avoids deriving the forward axis from a nose-tip-to-head-center
    # vector, which is diagonally downward and is not a valid face normal.
    eye_left = Vector(positions["EyeWhite.L"])
    eye_right = Vector(positions["EyeWhite.R"])
    iris_left = Vector(positions["BrownIris.L"])
    iris_right = Vector(positions["BrownIris.R"])
    eye_mid = (eye_left + eye_right) * 0.5
    jaw = Vector(positions["Jaw_Morphs"])
    forward_vec = ((iris_left - eye_left) + (iris_right - eye_right)) * 0.5
    up_vec = eye_mid - jaw
    if forward_vec.length < 1e-6 or up_vec.length < 1e-6:
        return ["Cannot infer face orientation from imported eye and jaw landmarks"]
    forward = forward_vec.normalized()
    up = up_vec.normalized()

    armature = next((obj for obj in bpy.context.scene.objects if obj.type == "ARMATURE"), None)
    bone_parents = {}
    if armature:
        for bone in armature.data.bones:
            bone_parents[bone.name] = bone.parent.name if bone.parent else None

    skin_bindings = {}
    for obj_name, expected_bone in EXPECTED_BINDINGS.items():
        obj = objects.get(obj_name)
        if obj is None:
            continue
        group = obj.vertex_groups.get(expected_bone)
        if group is None:
            continue
        weighted = False
        for vertex in obj.data.vertices:
            try:
                if group.weight(vertex.index) > 0.0:
                    weighted = True
                    break
            except (RuntimeError, AttributeError):
                continue
        if weighted:
            skin_bindings[obj_name] = expected_bone

    return validate_spatial_contract(
        positions, tuple(forward), tuple(up), bone_parents, skin_bindings
    )

def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--asset", type=Path, required=True, help="Avatar .glb asset")
    args = parser.parse_args(argv)
    errors = _validate_blender_asset(args.asset.resolve())
    if errors:
        print("Avatar spatial validation failed:")
        for error in errors:
            print(f" - {error}")
        return 1
    print("Avatar spatial contract passed.")
    print("Landmark positions, face orientation, bilateral layout, bone hierarchy and selected skin bindings are valid.")
    print("Note: rendered appearance and deformation still require visual review.")
    return 0


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else None
    raise SystemExit(main(argv))
