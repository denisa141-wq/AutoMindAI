"""Generate the first rigged AutoMindAI assistant GLB in Blender.

Run with Blender 4.x:
  blender --background --python tools/create_assistant_glb.py
Output:
  assets/automindai_assistant_female.glb

This is a procedural first-pass production asset, not a scanned or photorealistic human.
It includes the required facial shape keys and deform bones from avatar_rig_manifest.json.
"""
from pathlib import Path
import argparse
import sys
import struct
import zlib
import bpy
import bmesh
import math
import numpy as np
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parents[1]
script_args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
arg_parser = argparse.ArgumentParser()
arg_parser.add_argument("--output", type=Path, default=ROOT / "assets" / "automindai_assistant_female.glb")
arg_parser.add_argument("--allow-legacy-66bone-prototype", action="store_true", help="Explicitly allow archival generation of the retired 66-bone prototype")
arg_parser.add_argument("--skip-preview", action="store_true")
arg_parser.add_argument("--preview-lite", action="store_true", help="Render a compact QA set while keeping the full 24-frame facial animation")
parsed_args = arg_parser.parse_args(script_args)
if not parsed_args.allow_legacy_66bone_prototype:
    raise SystemExit("Retired 66-bone prototype: generation is disabled. Use the canonical Meta MHR 126-bone pipeline.")
OUT = parsed_args.output.resolve()
SKIP_PREVIEW = parsed_args.skip_preview
PREVIEW_LITE = parsed_args.preview_lite
OUT.parent.mkdir(parents=True, exist_ok=True)

# Start from an empty scene.
bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete(use_global=False)
for datablocks in (bpy.data.meshes, bpy.data.curves, bpy.data.materials, bpy.data.armatures):
    pass

def material(name, color, roughness=0.65, metallic=0.0):
    m = bpy.data.materials.new(name)
    m.diffuse_color = (*color, 1.0)
    m.use_nodes = True
    p = m.node_tree.nodes.get("Principled BSDF")
    p.inputs["Base Color"].default_value = (*color, 1.0)
    p.inputs["Roughness"].default_value = roughness
    p.inputs["Metallic"].default_value = metallic
    return m

SKIN = material("Porcelain warm skin", (0.72, 0.49, 0.39), 0.48)
_skin_shader = SKIN.node_tree.nodes.get("Principled BSDF")
if _skin_shader and "Subsurface Weight" in _skin_shader.inputs:
    _skin_shader.inputs["Subsurface Weight"].default_value = 0.12
    _skin_shader.inputs["Subsurface Radius"].default_value = (1.0, 0.42, 0.25)
    _skin_shader.inputs["Specular IOR Level"].default_value = 0.32
if _skin_shader:
    nodes = SKIN.node_tree.nodes
    links = SKIN.node_tree.links
    texcoord = nodes.new("ShaderNodeTexCoord")
    noise = nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 260.0
    noise.inputs["Detail"].default_value = 2.0
    noise.inputs["Roughness"].default_value = 0.68
    bump = nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.035
    bump.inputs["Distance"].default_value = 0.006
    links.new(texcoord.outputs["Generated"], noise.inputs["Vector"])
    links.new(noise.outputs["Fac"], bump.inputs["Height"])
    links.new(bump.outputs["Normal"], _skin_shader.inputs["Normal"])
    rough = nodes.new("ShaderNodeMapRange")
    rough.inputs["From Min"].default_value = 0.2
    rough.inputs["From Max"].default_value = 0.8
    rough.inputs["To Min"].default_value = 0.42
    rough.inputs["To Max"].default_value = 0.58
    links.new(noise.outputs["Fac"], rough.inputs["Value"])
    links.new(rough.outputs["Result"], _skin_shader.inputs["Roughness"])
HAIR = material("Natural silver hair #C2C7CF", (0.5395, 0.5711, 0.6240), 0.38, 0.015)
HAIR_LIGHT = material("Silver hair highlight", (0.694, 0.723, 0.776), 0.34, 0.01)
BROW = material("Cool ash-taupe eyebrows #777985", (0.184, 0.191, 0.221), 0.62, 0.0)
EYE_WHITE = material("Eye ivory", (0.92, 0.94, 0.96), 0.19)
IRIS = material("Grey-blue iris #8FAFC4", (0.27, 0.423, 0.552), 0.19, 0.01)
TEETH = material("Natural ivory enamel", (0.86, 0.80, 0.68), 0.30)
_teeth_shader = TEETH.node_tree.nodes.get("Principled BSDF")
if _teeth_shader and "Subsurface Weight" in _teeth_shader.inputs:
    _teeth_shader.inputs["Subsurface Weight"].default_value = 0.10
    _teeth_shader.inputs["Subsurface Radius"].default_value = (0.9, 0.55, 0.35)
GUM = material("Healthy gum tissue", (0.50, 0.17, 0.20), 0.42)
TONGUE = material("Moist tongue", (0.56, 0.20, 0.22), 0.34)
PUPIL = material("Pupil", (0.008, 0.014, 0.025), 0.18)
LIPS = material("Soft rose lips", (0.48, 0.16, 0.20), 0.48)
MOUTH_INNER = material("Natural mouth interior", (0.075, 0.018, 0.025), 0.88)
CLOTH = material("Matte graphite black AutoMindAI technical jacket", (0.018, 0.027, 0.042), 0.78, 0.0)
DARK = material("Dark jacket seam trim", (0.045, 0.065, 0.085), 0.62, 0.0)
BLUE_TRIM = material("Ice blue jacket trim", (0.24, 0.58, 0.92), 0.30, 0.14)

def uv_sphere(name, loc, scale, mat, segments=40, rings=28):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=segments, ring_count=rings, location=loc)
    o = bpy.context.object
    o.name = name
    o.scale = scale
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if mat:
        o.data.materials.append(mat)
    bpy.ops.object.shade_smooth()
    return o

def capsule(name, a, b, radius, mat, vertices=24):
    a, b = Vector(a), Vector(b)
    d = b - a
    mid = (a + b) * 0.5
    bpy.ops.mesh.primitive_cylinder_add(vertices=vertices, radius=radius, depth=d.length, location=mid)
    o = bpy.context.object
    o.name = name
    o.rotation_mode = "QUATERNION"
    o.rotation_quaternion = d.to_track_quat("Z", "Y")
    if mat:
        o.data.materials.append(mat)
    bevel = o.modifiers.new("Soft rounded edges", "BEVEL")
    bevel.width = radius * 0.45
    bevel.segments = 3
    return o


def eyelid_arc(name, points, radius, mat):
    """Create a smooth, beveled eyelid rim and convert it to a skinned mesh."""
    data = bpy.data.curves.new(name + "Curve", type="CURVE")
    data.dimensions = "3D"
    data.resolution_u = 16
    data.bevel_depth = radius
    data.bevel_resolution = 4
    spline = data.splines.new("BEZIER")
    spline.bezier_points.add(len(points) - 1)
    for point, co in zip(spline.bezier_points, points):
        point.co = co
        point.handle_left_type = "AUTO"
        point.handle_right_type = "AUTO"
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.convert(target="MESH")
    obj = bpy.context.object
    obj.name = name
    obj.data.materials.append(mat)
    bpy.ops.object.shade_smooth()
    return obj

arm_data = bpy.data.armatures.new("AutoMindAI Assistant Rig")
rig = bpy.data.objects.new("AutoMindAI_Female_Rig", arm_data)
bpy.context.collection.objects.link(rig)
bpy.context.view_layer.objects.active = rig
rig.select_set(True)
bpy.ops.object.mode_set(mode="EDIT")
bones = {}
def bone(name, head, tail, parent=None):
    b = arm_data.edit_bones.new(name)
    b.head, b.tail = head, tail
    if parent:
        b.parent = bones[parent]
    bones[name] = b

bone("Root", (0, 0, 0.05), (0, 0, 0.45))
# Continuous humanoid axial chain: pelvis -> three spine segments -> two neck segments -> head.
bone("Pelvis", (0, 0.0, 0.45), (0, 0.0, 0.90), "Root")
bone("Spine_01", (0, 0.0, 0.90), (0, 0.0, 1.10), "Pelvis")
bone("Spine_02", (0, 0.0, 1.10), (0, 0.0, 1.30), "Spine_01")
bone("Spine_03", (0, 0.0, 1.30), (0, 0.0, 1.49), "Spine_02")
bone("Neck_01", (0, 0.0, 1.49), (0, 0.0, 1.63), "Spine_03")
bone("Neck_02", (0, 0.0, 1.63), (0, 0.0, 1.80), "Neck_01")
bone("Head", (0, 0.0, 1.80), (0, 0.0, 2.45), "Neck_02")
# Shoulder girdle and upper-arm pivots; mirrored and parented to the upper spine.
bone("Clavicle.L", (-0.08, 0.0, 1.43), (-0.34, 0.0, 1.39), "Spine_03")
bone("UpperArm.L", (-0.34, 0.0, 1.39), (-0.62, 0.0, 1.18), "Clavicle.L")
bone("Clavicle.R", (0.08, 0.0, 1.43), (0.34, 0.0, 1.39), "Spine_03")
bone("UpperArm.R", (0.34, 0.0, 1.39), (0.62, 0.0, 1.18), "Clavicle.R")
bone("Jaw", (0.0, -0.02, 1.82), (0.0, -0.02, 1.55), "Head")
bone("Eye.L", (-0.25, -0.31, 1.88), (-0.25, -0.43, 1.88), "Head")
bone("Eye.R", (0.25, -0.31, 1.88), (0.25, -0.43, 1.88), "Head")
bone("Hair.Front.01", (0, -0.05, 2.36), (0, -0.16, 2.12), "Head")
bone("Hair.Front.02", (0, -0.16, 2.12), (0, -0.22, 1.91), "Hair.Front.01")
bone("Hair.Side.L.01", (-0.39, 0.0, 2.20), (-0.48, 0.0, 1.72), "Head")
bone("Hair.Side.R.01", (0.39, 0.0, 2.20), (0.48, 0.0, 1.72), "Head")
# Secondary hair chains so runtime spring physics can bend hair along its length.
bone("Hair.Side.L.02", (-0.48, 0.0, 1.72), (-0.50, 0.01, 1.45), "Hair.Side.L.01")
bone("Hair.Side.L.03", (-0.50, 0.01, 1.45), (-0.50, 0.02, 1.18), "Hair.Side.L.02")
bone("Hair.Side.R.02", (0.48, 0.0, 1.72), (0.50, 0.01, 1.45), "Hair.Side.R.01")
bone("Hair.Side.R.03", (0.50, 0.01, 1.45), (0.50, 0.02, 1.18), "Hair.Side.R.02")
bone("Hair.Back.01", (0.0, 0.40, 2.15), (0.0, 0.40, 1.80), "Head")
bone("Hair.Back.02", (0.0, 0.40, 1.80), (0.0, 0.36, 1.50), "Hair.Back.01")
bone("Hair.Back.03", (0.0, 0.36, 1.50), (0.0, 0.34, 1.20), "Hair.Back.02")

# Full-body limb rig — stage 2. Coordinates use the existing face-forward (-Y) convention.
# Arms extend laterally from the existing shoulder pivots.
for side, sign in (("L", -1.0), ("R", 1.0)):
    elbow = (sign * 0.62, 0.0, 1.18)
    wrist = (sign * 0.72, -0.015, 0.88)
    palm = (sign * 0.76, -0.025, 0.65)
    bone(f"Forearm.{side}", elbow, wrist, f"UpperArm.{side}")
    bone(f"Hand.{side}", wrist, palm, f"Forearm.{side}")

    # Three articulated phalanges for each finger; the thumb has two.
    finger_offsets = (("Index", -0.060, 0.135), ("Middle", -0.020, 0.155),
                      ("Ring", 0.020, 0.145), ("Pinky", 0.060, 0.115))
    for digit, offset, length in finger_offsets:
        x = sign * (0.76 + offset)
        z0 = 0.65
        previous = f"Hand.{side}"
        segment_lengths = (length * 0.38, length * 0.34, length * 0.28)
        for index, segment_length in enumerate(segment_lengths, start=1):
            head = (x, -0.035, z0)
            z0 -= segment_length
            tail = (x + sign * offset * 0.08, -0.040, z0)
            name = f"Finger.{digit}.{side}.{index:02d}"
            bone(name, head, tail, previous)
            previous = name
    thumb_root = (sign * 0.79, -0.025, 0.62)
    thumb_mid = (sign * 0.88, -0.035, 0.55)
    thumb_tip = (sign * 0.92, -0.040, 0.48)
    bone(f"Thumb.{side}.01", thumb_root, thumb_mid, f"Hand.{side}")
    bone(f"Thumb.{side}.02", thumb_mid, thumb_tip, f"Thumb.{side}.01")

    # Lower-body chain from pelvis to toe.
    hip = (sign * 0.18, 0.0, 0.59)
    knee = (sign * 0.20, 0.0, 0.31)
    ankle = (sign * 0.20, 0.0, 0.075)
    foot_front = (sign * 0.20, -0.22, 0.035)
    toe_tip = (sign * 0.20, -0.34, 0.035)
    bone(f"Thigh.{side}", hip, knee, "Pelvis")
    bone(f"Shin.{side}", knee, ankle, f"Thigh.{side}")
    bone(f"Foot.{side}", ankle, foot_front, f"Shin.{side}")
    bone(f"Toe.{side}", foot_front, toe_tip, f"Foot.{side}")

bpy.ops.object.mode_set(mode="OBJECT")
for b in arm_data.bones:
    b.use_deform = True

def skin_to(obj, bone_name):
    obj.parent = rig
    mod = obj.modifiers.new("Assistant Armature", "ARMATURE")
    mod.object = rig
    vg = obj.vertex_groups.new(name=bone_name)
    vg.add(list(range(len(obj.data.vertices))), 1.0, "REPLACE")
    if obj.name.startswith(("Hair", "LongHair", "FrontFringe", "FrontLock")):
        try:
            obj.visible_shadow = False
        except (AttributeError, TypeError):
            pass
    return obj


def add_eye_blink_morphs(obj, side):
    """Give each eye component blink and four independent gaze directions."""
    bpy.context.view_layer.objects.active = obj
    obj.shape_key_add(name="Basis")
    controls = (
        ("eyeBlinkLeft", "L", (0.0, 0.0, -0.010)),
        ("eyeBlinkRight", "R", (0.0, 0.0, -0.010)),
        ("eyeLookUpLeft", "L", (0.0, 0.0, 0.010)),
        ("eyeLookDownLeft", "L", (0.0, 0.0, -0.010)),
        ("eyeLookInLeft", "L", (0.010, 0.0, 0.0)),
        ("eyeLookOutLeft", "L", (-0.010, 0.0, 0.0)),
        ("eyeLookUpRight", "R", (0.0, 0.0, 0.010)),
        ("eyeLookDownRight", "R", (0.0, 0.0, -0.010)),
        ("eyeLookInRight", "R", (-0.010, 0.0, 0.0)),
        ("eyeLookOutRight", "R", (0.010, 0.0, 0.0)),
    )
    # Each eye Model receives only its own blink plus four gaze channels.
    selected = [item for item in controls if item[1] == side]
    for morph_name, _, delta in selected:
        key = obj.shape_key_add(name=morph_name)
        for index, vertex in enumerate(obj.data.vertices):
            if morph_name.startswith("eyeBlink"):
                key.data[index].co.z = vertex.co.z * 0.12
            else:
                key.data[index].co += Vector(delta)



def add_zone_morphs(obj, morphs):
    """Add independently named, bounded morph controls to a facial component.

    Each entry is (name, dx, dy, dz). The displacement is softly weighted
    toward the visible/front-facing portion of the component.
    """
    bpy.context.view_layer.objects.active = obj
    if not obj.data.shape_keys:
        obj.shape_key_add(name="Basis")
    for name, dx, dy, dz in morphs:
        key = obj.shape_key_add(name=name)
        for index, vertex in enumerate(obj.data.vertices):
            co = vertex.co
            front_weight = max(0.25, min(1.0, abs(co.y) / max(0.001, max(abs(v.co.y) for v in obj.data.vertices))))
            key.data[index].co += Vector((dx, dy, dz)) * front_weight



def add_lip_morphs(obj, lower=False):
    bpy.context.view_layer.objects.active = obj
    obj.shape_key_add(name="Basis")
    names = (
        "mouthSmileLeft", "mouthSmileRight", "mouthFrownLeft",
        "mouthFrownRight", "jawOpen", "mouthPucker"
    )
    for name in names:
        key = obj.shape_key_add(name=name)
        for index, vertex in enumerate(obj.data.vertices):
            x, y, z = vertex.co
            side = -1.0 if name.endswith("Left") else 1.0
            if name.startswith("mouthSmile") and x * side > 0:
                key.data[index].co.z += abs(x) * 0.22
            elif name.startswith("mouthFrown") and x * side > 0:
                key.data[index].co.z -= abs(x) * 0.22
            elif name == "jawOpen" and lower:
                key.data[index].co.z -= 0.22
            elif name == "mouthPucker":
                key.data[index].co.y -= 0.18

torso = uv_sphere("Uniform torso", (0, 0.02, 0.83), (0.55, 0.30, 0.73), CLOTH)
def skin_torso_axially(obj):
    """Blend torso vertices across pelvis/spine bones; add clavicle influence at shoulders."""
    groups = {name: obj.vertex_groups.new(name=name)
              for name in ("Pelvis", "Spine_01", "Spine_02", "Spine_03",
                           "Clavicle.L", "Clavicle.R")}
    centers = (0.80, 1.02, 1.23, 1.43)
    for vertex in obj.data.vertices:
        world_z = vertex.co.z + obj.location.z
        world_x = vertex.co.x + obj.location.x
        if world_z <= centers[0]:
            weights = [1.0, 0.0, 0.0, 0.0]
        elif world_z >= centers[-1]:
            weights = [0.0, 0.0, 0.0, 1.0]
        else:
            segment = next(i for i in range(3) if centers[i] <= world_z <= centers[i+1])
            t = (world_z - centers[segment]) / (centers[segment+1] - centers[segment])
            weights = [0.0] * 4
            weights[segment], weights[segment+1] = 1.0-t, t
        shoulder_weight = max(0.0, min(0.30,
            (world_z - 1.20) * 0.75)) * max(0.0, min(1.0, (abs(world_x) - 0.20) / 0.22))
        if shoulder_weight:
            weights = [w * (1.0 - shoulder_weight) for w in weights]
            side = "Clavicle.L" if world_x < 0 else "Clavicle.R"
            groups[side].add([vertex.index], shoulder_weight, "REPLACE")
        for name, weight in zip(("Pelvis", "Spine_01", "Spine_02", "Spine_03"), weights):
            if weight > 1e-6:
                groups[name].add([vertex.index], weight, "REPLACE")
    obj.parent = rig
    modifier = obj.modifiers.new("Assistant Armature", "ARMATURE")
    modifier.object = rig


skin_torso_axially(torso)
neck = uv_sphere("Neck mesh", (0, 0, 1.48), (0.19, 0.19, 0.34), SKIN)
skin_to(neck, "Neck_01")
collar = uv_sphere("Uniform collar", (0, -0.015, 1.35), (0.31, 0.27, 0.12), DARK)
skin_to(collar, "Spine_03")


# Procedural limb geometry, each segment bound to its matching deform bone.
def create_rig_segment(name, start, end, radius, mat, bone_name, vertices=24):
    obj = capsule(name, start, end, radius, mat, vertices)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.shade_smooth()
    skin_to(obj, bone_name)
    return obj

for side, sign in (("L", -1.0), ("R", 1.0)):
    shoulder = (sign * 0.34, 0.0, 1.39)
    elbow = (sign * 0.62, 0.0, 1.18)
    wrist = (sign * 0.72, -0.015, 0.88)
    palm = (sign * 0.76, -0.025, 0.65)
    create_rig_segment(f"UpperArm_{side}", shoulder, elbow, 0.105, CLOTH, f"UpperArm.{side}")
    create_rig_segment(f"Forearm_{side}", elbow, wrist, 0.078, CLOTH, f"Forearm.{side}")
    create_rig_segment(f"Hand_{side}", wrist, palm, 0.064, SKIN, f"Hand.{side}")
    elbow_joint = uv_sphere(f"ElbowJoint_{side}", elbow, (0.078, 0.075, 0.078), CLOTH)
    skin_to(elbow_joint, f"UpperArm.{side}")
    wrist_joint = uv_sphere(f"WristJoint_{side}", wrist, (0.052, 0.050, 0.052), SKIN)
    skin_to(wrist_joint, f"Hand.{side}")

    finger_offsets = (("Index", -0.060, 0.135), ("Middle", -0.020, 0.155),
                      ("Ring", 0.020, 0.145), ("Pinky", 0.060, 0.115))
    for digit, offset, length in finger_offsets:
        x = sign * (0.76 + offset)
        z0 = 0.65
        segment_lengths = (length * 0.38, length * 0.34, length * 0.28)
        previous = f"Hand.{side}"
        for index, segment_length in enumerate(segment_lengths, start=1):
            start = (x, -0.035, z0)
            z0 -= segment_length
            end = (x + sign * offset * 0.08, -0.040, z0)
            bone_name = f"Finger.{digit}.{side}.{index:02d}"
            create_rig_segment(f"{bone_name}_Mesh", start, end, 0.014 if index < 3 else 0.012,
                               SKIN, bone_name, 12)
    thumb_root = (sign * 0.79, -0.025, 0.62)
    thumb_mid = (sign * 0.88, -0.035, 0.55)
    thumb_tip = (sign * 0.92, -0.040, 0.48)
    create_rig_segment(f"Thumb_{side}_01", thumb_root, thumb_mid, 0.022, SKIN, f"Thumb.{side}.01", 16)
    create_rig_segment(f"Thumb_{side}_02", thumb_mid, thumb_tip, 0.018, SKIN, f"Thumb.{side}.02", 16)

    hip = (sign * 0.18, 0.0, 0.59)
    knee = (sign * 0.20, 0.0, 0.31)
    ankle = (sign * 0.20, 0.0, 0.075)
    foot_front = (sign * 0.20, -0.22, 0.035)
    toe_tip = (sign * 0.20, -0.34, 0.035)
    create_rig_segment(f"Thigh_{side}", hip, knee, 0.125, CLOTH, f"Thigh.{side}")
    create_rig_segment(f"Shin_{side}", knee, ankle, 0.085, CLOTH, f"Shin.{side}")
    create_rig_segment(f"Foot_{side}", ankle, foot_front, 0.090, DARK, f"Foot.{side}")
    create_rig_segment(f"Toe_{side}", foot_front, toe_tip, 0.065, DARK, f"Toe.{side}")
    knee_joint = uv_sphere(f"KneeJoint_{side}", knee, (0.086, 0.080, 0.086), CLOTH)
    skin_to(knee_joint, f"Thigh.{side}")
    ankle_joint = uv_sphere(f"AnkleJoint_{side}", ankle, (0.060, 0.060, 0.060), DARK)
    skin_to(ankle_joint, f"Foot.{side}")


# First-pass anatomical muscle volumes. These are rig-bound contour meshes,
# not a final anatomical skin simulation; each volume follows its primary bone.
MUSCLE_CONTOUR = material("Graphite anatomical contour", (0.030, 0.043, 0.060), 0.72, 0.0)

def create_muscle_volume(name, location, scale, bone_name, mat=MUSCLE_CONTOUR):
    obj = uv_sphere(name, location, scale, mat, segments=32, rings=20)
    skin_to(obj, bone_name)
    return obj

for side, sign in (("L", -1.0), ("R", 1.0)):
    # Shoulder and upper arm: deltoid, biceps and triceps.
    create_muscle_volume(f"Muscle_Deltoid_{side}",
        (sign * 0.385, -0.035, 1.365), (0.135, 0.145, 0.145), f"UpperArm.{side}")
    create_muscle_volume(f"Muscle_BicepsBrachii_{side}",
        (sign * 0.505, -0.078, 1.265), (0.078, 0.092, 0.155), f"UpperArm.{side}")
    create_muscle_volume(f"Muscle_TricepsBrachii_{side}",
        (sign * 0.505, 0.070, 1.265), (0.078, 0.086, 0.155), f"UpperArm.{side}")

    # Forearm flexor/extensor muscle masses.
    create_muscle_volume(f"Muscle_ForearmFlexors_{side}",
        (sign * 0.675, -0.070, 1.015), (0.060, 0.074, 0.135), f"Forearm.{side}")
    create_muscle_volume(f"Muscle_ForearmExtensors_{side}",
        (sign * 0.675, 0.055, 1.015), (0.058, 0.070, 0.132), f"Forearm.{side}")

    # Chest and back contour volumes attach to the axial torso chain.
    create_muscle_volume(f"Muscle_PectoralisMajor_{side}",
        (sign * 0.205, -0.245, 1.225), (0.205, 0.075, 0.125), "Spine_03")
    create_muscle_volume(f"Muscle_LatissimusDorsi_{side}",
        (sign * 0.335, 0.305, 1.105), (0.145, 0.080, 0.235), "Spine_02")
    create_muscle_volume(f"Muscle_GluteusMaximus_{side}",
        (sign * 0.135, 0.275, 0.585), (0.155, 0.120, 0.135), "Pelvis")

    # Lower limb: quadriceps, hamstrings, calf and anterior shin.
    create_muscle_volume(f"Muscle_Quadriceps_{side}",
        (sign * 0.200, -0.075, 0.465), (0.095, 0.090, 0.165), f"Thigh.{side}")
    create_muscle_volume(f"Muscle_Hamstrings_{side}",
        (sign * 0.200, 0.075, 0.465), (0.088, 0.085, 0.160), f"Thigh.{side}")
    create_muscle_volume(f"Muscle_Gastrocnemius_{side}",
        (sign * 0.200, 0.035, 0.205), (0.078, 0.085, 0.115), f"Shin.{side}")
    create_muscle_volume(f"Muscle_TibialisAnterior_{side}",
        (sign * 0.200, -0.075, 0.195), (0.052, 0.060, 0.115), f"Shin.{side}")

# Central abdominal contour follows the three axial spine segments.
create_muscle_volume("Muscle_RectusAbdominis_Upper",
    (0.0, -0.274, 1.095), (0.145, 0.052, 0.125), "Spine_02")
create_muscle_volume("Muscle_RectusAbdominis_Lower",
    (0.0, -0.274, 0.885), (0.135, 0.050, 0.105), "Spine_01")


# Stage 2 connective-tissue links. These are tapered rigged proxy meshes:
# their ends blend between adjacent deform bones; they are not medical anatomy.
TENDON_MAT = material("Tendon warm ivory", (0.72, 0.62, 0.48), 0.56, 0.0)
LIGAMENT_MAT = material("Ligament muted ivory", (0.48, 0.43, 0.34), 0.64, 0.0)

def create_rigged_link(name, start, end, radius, bone_a, bone_b, mat, rings=7, sides=8):
    start_v, end_v = Vector(start), Vector(end)
    axis = end_v - start_v
    if axis.length < 1e-5:
        raise ValueError(f"{name}: link endpoints must be distinct")
    direction = axis.normalized()
    reference = Vector((0.0, 1.0, 0.0))
    if abs(direction.dot(reference)) > 0.92:
        reference = Vector((1.0, 0.0, 0.0))
    tangent = direction.cross(reference).normalized()
    bitangent = direction.cross(tangent).normalized()
    vertices, faces = [], []
    for ring_index in range(rings):
        t = ring_index / (rings - 1)
        center = start_v.lerp(end_v, t)
        taper = 0.62 + 0.38 * math.sin(math.pi * t) ** 0.45
        ring_radius = radius * taper
        for side_index in range(sides):
            angle = 2.0 * math.pi * side_index / sides
            offset = tangent * math.cos(angle) + bitangent * math.sin(angle)
            vertices.append(tuple(center + offset * ring_radius))
    for ring_index in range(rings - 1):
        for side_index in range(sides):
            a = ring_index * sides + side_index
            b = ring_index * sides + (side_index + 1) % sides
            faces.append((a, b, b + sides, a + sides))
    faces.append(tuple(range(sides - 1, -1, -1)))
    last = (rings - 1) * sides
    faces.append(tuple(last + i for i in range(sides)))
    mesh = bpy.data.meshes.new(name + "Mesh")
    mesh.from_pydata(vertices, [], faces)
    mesh.materials.append(mat)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    for polygon in mesh.polygons:
        polygon.use_smooth = True
    obj.parent = rig
    group_a = obj.vertex_groups.new(name=bone_a)
    group_b = obj.vertex_groups.new(name=bone_b)
    for ring_index in range(rings):
        t = ring_index / (rings - 1)
        indices = list(range(ring_index * sides, (ring_index + 1) * sides))
        weight_b = t
        weight_a = 1.0 - t
        if weight_a > 1e-5:
            group_a.add(indices, weight_a, "REPLACE")
        if weight_b > 1e-5:
            group_b.add(indices, weight_b, "REPLACE")
    modifier = obj.modifiers.new("Assistant Connective Tissue Armature", "ARMATURE")
    modifier.object = rig
    return obj

for side, sign in (("L", -1.0), ("R", 1.0)):
    # Elbow collateral bands: upper arm to forearm, medial and lateral sides.
    create_rigged_link(f"Ligament_ElbowMedial_{side}",
        (sign * 0.585, -0.045, 1.225), (sign * 0.605, -0.050, 1.145),
        0.018, f"UpperArm.{side}", f"Forearm.{side}", LIGAMENT_MAT)
    create_rigged_link(f"Ligament_ElbowLateral_{side}",
        (sign * 0.655, 0.035, 1.220), (sign * 0.635, 0.045, 1.145),
        0.016, f"UpperArm.{side}", f"Forearm.{side}", LIGAMENT_MAT)

    # Wrist retinaculum proxy spans the forearm/hand transition.
    create_rigged_link(f"Ligament_WristRetinaculum_{side}",
        (sign * 0.705, -0.070, 0.900), (sign * 0.735, -0.075, 0.845),
        0.014, f"Forearm.{side}", f"Hand.{side}", LIGAMENT_MAT)

    # Knee collateral bands and patellar tendon span thigh/shin.
    create_rigged_link(f"Ligament_KneeMedial_{side}",
        (sign * 0.155, -0.040, 0.345), (sign * 0.160, -0.045, 0.275),
        0.020, f"Thigh.{side}", f"Shin.{side}", LIGAMENT_MAT)
    create_rigged_link(f"Ligament_KneeLateral_{side}",
        (sign * 0.245, 0.035, 0.345), (sign * 0.240, 0.040, 0.275),
        0.020, f"Thigh.{side}", f"Shin.{side}", LIGAMENT_MAT)
    create_rigged_link(f"Tendon_Patellar_{side}",
        (sign * 0.200, -0.135, 0.365), (sign * 0.200, -0.135, 0.245),
        0.026, f"Thigh.{side}", f"Shin.{side}", TENDON_MAT)

    # Achilles tendon proxy links the posterior lower leg to the heel/foot.
    create_rigged_link(f"Tendon_Achilles_{side}",
        (sign * 0.200, 0.115, 0.205), (sign * 0.200, 0.105, 0.075),
        0.028, f"Shin.{side}", f"Foot.{side}", TENDON_MAT)


head = uv_sphere("Face_Morphs", (0, 0, 1.98), (0.47, 0.405, 0.60), SKIN, 96, 64)
# Anatomical first-pass shaping over the base head volume.
# Shape the base ellipsoid into a softer silhouette: narrower temples and jaw, gently fuller cheekbones.
# Coordinates: face points toward -Y; all deformations are smooth and bounded.
def _head_gaussian(value, center, width):
    return math.exp(-((value - center) / width) ** 2)

for vertex in head.data.vertices:
    x, y, z = vertex.co
    z_norm = z / 0.60
    abs_x = abs(x) / 0.47
    front = max(0.0, min(1.0, (-y - 0.035) / 0.30))

    # Taper the lower jaw toward a narrower, softly squared chin.
    if z_norm < -0.08:
        jaw_t = min(1.0, max(0.0, (-z_norm - 0.08) / 0.88))
        vertex.co.x *= 1.0 - 0.27 * jaw_t
        vertex.co.y *= 1.0 - 0.045 * jaw_t

    # Cheekbone volume and temporal transition.
    cheek = _head_gaussian(abs_x, 0.56, 0.25) * _head_gaussian(z_norm, 0.02, 0.23) * front
    vertex.co.x *= 1.0 + 0.075 * cheek
    vertex.co.y -= 0.012 * cheek
    temple = _head_gaussian(abs_x, 0.82, 0.20) * _head_gaussian(z_norm, 0.34, 0.34)
    vertex.co.x *= 1.0 - 0.055 * temple

    # Recessed orbital regions with a subtle supraorbital/brow transition.
    orbit = _head_gaussian(abs_x, 0.43, 0.20) * _head_gaussian(z_norm, 0.18, 0.16) * front
    brow = _head_gaussian(abs_x, 0.43, 0.22) * _head_gaussian(z_norm, 0.39, 0.10) * front
    vertex.co.y += 0.012 * orbit
    vertex.co.y -= 0.008 * brow

    # Continuous bridge, tip and alar transitions; avoid a detached primitive nose.
    bridge = _head_gaussian(abs_x, 0.0, 0.17) * _head_gaussian(z_norm, -0.055, 0.29) * front
    tip = _head_gaussian(abs_x, 0.0, 0.19) * _head_gaussian(z_norm, -0.31, 0.13) * front
    alae = _head_gaussian(abs_x, 0.27, 0.13) * _head_gaussian(z_norm, -0.29, 0.12) * front
    vertex.co.y -= 0.028 * bridge + 0.042 * tip + 0.014 * alae

    # Subtle perioral support, philtrum transition and chin pad.
    muzzle = _head_gaussian(abs_x, 0.24, 0.28) * _head_gaussian(z_norm, -0.43, 0.16) * front
    philtrum = _head_gaussian(abs_x, 0.0, 0.09) * _head_gaussian(z_norm, -0.43, 0.10) * front
    chin = _head_gaussian(abs_x, 0.0, 0.28) * _head_gaussian(z_norm, -0.77, 0.15) * front
    vertex.co.y -= 0.008 * muzzle
    vertex.co.y += 0.004 * philtrum
    vertex.co.y -= 0.012 * chin

    # Preserve a rounded cranial vault and slightly flatten the rear skull.
    if y > 0.18:
        vertex.co.y *= 0.94
head.data.update()
skin_to(head, "Head")
bpy.context.view_layer.objects.active = head
head.shape_key_add(name="Basis")
targets = [
    "eyeBlinkLeft", "eyeBlinkRight", "browDownLeft", "browDownRight",
    "browInnerUpLeft", "browInnerUpRight", "mouthSmileLeft", "mouthSmileRight",
    "mouthFrownLeft", "mouthFrownRight", "jawOpen", "mouthPucker"
]
for name in targets:
    key = head.shape_key_add(name=name)
    for i, v in enumerate(head.data.vertices):
        x, y, z = v.co
        side_match = (x < 0) if name.endswith("Left") else (x > 0)
        if name.startswith("eyeBlink") and side_match and 0.02 < z < 0.25 and y < -0.25:
            key.data[i].co.z -= 0.10
        elif name.startswith("browDown") and side_match and abs(x) > 0.08 and 0.25 < z < 0.43 and y < -0.22:
            key.data[i].co.z -= 0.025
        elif name.startswith("browInnerUp") and side_match and abs(x) < 0.20 and 0.25 < z < 0.43 and y < -0.22:
            key.data[i].co.z += 0.10
        elif name.startswith("mouthSmile") and side_match and 0.035 < abs(x) < 0.34 and -0.39 < z < -0.075 and y < -0.235:
            # Lift a broad mouth-corner/cheek arc, not just a few central vertices.
            corner_weight = min(1.0, max(0.0, (abs(x) - 0.035) / 0.18))
            front_weight = min(1.0, max(0.0, (-y - 0.235) / 0.12))
            key.data[i].co.z += 0.070 * corner_weight * front_weight
            key.data[i].co.x += (-1.0 if name.endswith("Left") else 1.0) * 0.012 * corner_weight * front_weight
        elif name.startswith("mouthFrown") and side_match and 0.05 < abs(x) < 0.25 and -0.34 < z < -0.12 and y < -0.30:
            key.data[i].co.z -= 0.035
        elif name == "jawOpen" and -0.22 < x < 0.22 and -0.40 < z < -0.16 and y < -0.20:
            key.data[i].co.z -= 0.075
        elif name == "mouthPucker" and abs(x) < 0.16 and -0.16 < z < 0.04 and y < -0.30:
            key.data[i].co.y -= 0.045


def split_face_morph_mesh(source, upper_name, lower_name, upper_targets, lower_targets, split_z=0.12):
    """Split the face surface into two watertight-by-shared-boundary regions.

    Qt Quick 3D 6.8 supports at most eight morph targets per Model. Keeping
    upper-face and lower-face shape keys on separate mesh objects preserves
    all named controls without overlapping duplicate surfaces.
    """
    source_mesh = source.data
    source_keys = source_mesh.shape_keys.key_blocks
    # Free the intended upper-face name before creating the replacement object.
    source.name = upper_name + "_Source"
    regions = (
        (upper_name, upper_targets, True),
        (lower_name, lower_targets, False),
    )
    created = []
    for object_name, target_names, is_upper in regions:
        selected_polygons = []
        used_vertices = set()
        for polygon in source_mesh.polygons:
            center_z = sum(source_mesh.vertices[index].co.z for index in polygon.vertices) / len(polygon.vertices)
            if (center_z >= split_z) == is_upper:
                selected_polygons.append(polygon)
                used_vertices.update(polygon.vertices)
        vertex_indices = sorted(used_vertices)
        remap = {old_index: new_index for new_index, old_index in enumerate(vertex_indices)}
        vertices = [source_mesh.vertices[index].co[:] for index in vertex_indices]
        faces = [[remap[index] for index in polygon.vertices] for polygon in selected_polygons]
        mesh = bpy.data.meshes.new(object_name + "Mesh")
        mesh.from_pydata(vertices, [], faces)
        mesh.materials.clear()
        for material_slot in source_mesh.materials:
            mesh.materials.append(material_slot)
        mesh.update()
        obj = bpy.data.objects.new(object_name, mesh)
        bpy.context.collection.objects.link(obj)
        obj.location = source.location.copy()
        obj.rotation_mode = source.rotation_mode
        obj.rotation_euler = source.rotation_euler.copy()
        obj.rotation_quaternion = source.rotation_quaternion.copy()
        obj.scale = source.scale.copy()
        for new_polygon, old_polygon in zip(mesh.polygons, selected_polygons):
            new_polygon.material_index = old_polygon.material_index
            new_polygon.use_smooth = old_polygon.use_smooth
        basis = obj.shape_key_add(name="Basis")
        for new_index, old_index in enumerate(vertex_indices):
            basis.data[new_index].co = source_keys["Basis"].data[old_index].co
        for target_name in target_names:
            target = obj.shape_key_add(name=target_name)
            source_target = source_keys[target_name]
            for new_index, old_index in enumerate(vertex_indices):
                target.data[new_index].co = source_target.data[old_index].co
        skin_to(obj, "Head")
        created.append(obj)
    bpy.data.objects.remove(source, do_unlink=True)
    return created


upper_face_targets = [
    "eyeBlinkLeft", "eyeBlinkRight", "browDownLeft",
    "browDownRight", "browInnerUpLeft", "browInnerUpRight",
]
lower_face_targets = [
    "mouthSmileLeft", "mouthSmileRight", "mouthFrownLeft",
    "mouthFrownRight", "jawOpen", "mouthPucker",
]
head, lower_face = split_face_morph_mesh(
    head, "Face_Morphs", "FaceLower_Morphs",
    upper_face_targets, lower_face_targets,
)

# ---------------------------------------------------------------------------
# Surface-fitted cool ash-taupe eyebrow groom: 360 tapered fibers per side, projected
# onto the actual upper-face mesh and weighted to the Head bone.
# ---------------------------------------------------------------------------
def create_eyebrow_groom(side, center_x, count=360):
    rng = np.random.default_rng(20261211 + (0 if side == "L" else 1))
    sign = -1.0 if side == "L" else 1.0
    guides = (
        Vector((center_x - sign * 0.080, -0.340, 0.170)),
        Vector((center_x, -0.365, 0.205)),
        Vector((center_x + sign * 0.080, -0.340, 0.170)),
    )
    curve = bpy.data.curves.new(f"AM_{side}_Eyebrow_Groom_Curve", "CURVE")
    curve.dimensions = "3D"
    curve.resolution_u = 1
    curve.bevel_depth = 0.00070
    curve.bevel_resolution = 2
    bpy.context.view_layer.update()
    for _ in range(count):
        t = float(rng.random())
        u = 1.0 - t
        guide = guides[0] * (u*u) + guides[1] * (2.0*u*t) + guides[2] * (t*t)
        jitter = Vector((rng.uniform(-0.0020, 0.0020), rng.uniform(-0.0010, 0.0010), rng.uniform(-0.0020, 0.0020)))
        hit, location, normal, _ = head.closest_point_on_mesh(guide + jitter)
        if not hit:
            raise RuntimeError(f"Could not project {side} eyebrow strand root onto Face_Morphs")
        normal_world = (head.matrix_world.to_3x3() @ normal).normalized()
        tangent_world = (head.matrix_world.to_3x3() @ (guides[2] - guides[0])).normalized()
        up_world = Vector((0.0, 0.0, 1.0)) - normal_world * normal_world.z
        up_world.normalize()
        root = head.matrix_world @ location + normal_world * 0.00035
        length = rng.uniform(0.0055, 0.0105) * max(0.35, math.sin(math.pi*t) ** 0.35)
        sweep = tangent_world * rng.uniform(-0.0025, 0.0025)
        coords = (root, root + up_world*length*0.28 + sweep*0.20,
                  root + up_world*length*0.72 + sweep*0.65, root + up_world*length + sweep)
        spline = curve.splines.new("POLY")
        spline.points.add(len(coords)-1)
        for point_index, (point, co) in enumerate(zip(spline.points, coords)):
            point.co = (*co, 1.0)
            point.radius = (1.0, 0.82, 0.48, 0.08)[point_index]
    obj = bpy.data.objects.new(f"AM_{side}_Eyebrow_Groom", curve)
    bpy.context.collection.objects.link(obj)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.convert(target="MESH")
    obj = bpy.context.object
    obj.name = f"AM_{side}_Eyebrow_Groom"
    obj.data.materials.append(BROW)
    obj["AutoMindAI_Role"] = "EyebrowGroom"
    obj["Side"] = side
    obj["StrandCount"] = count
    obj["SurfaceFittedTo"] = "Face_Morphs"
    skin_to(obj, "Head")
    obj.shape_key_add(name="Basis")
    down_name = "browDownLeft" if side == "L" else "browDownRight"
    inner_name = "browInnerUpLeft" if side == "L" else "browInnerUpRight"
    down = obj.shape_key_add(name=down_name)
    inner = obj.shape_key_add(name=inner_name)
    inner_x = center_x - sign * 0.040
    for index, vertex in enumerate(obj.data.vertices):
        outer_weight = max(0.0, 1.0 - abs(vertex.co.x-center_x)/0.090)
        inner_weight = max(0.0, 1.0 - abs(vertex.co.x-inner_x)/0.045)
        down.data[index].co.z -= 0.0012 * outer_weight
        inner.data[index].co.z += 0.0015 * inner_weight
    return obj


create_eyebrow_groom("L", -0.205)
create_eyebrow_groom("R", 0.205)

# ---------------------------------------------------------------------------
# Realistic eyes: painted iris and sclera textures, clear cornea, caruncle,
# lashes. Textures are generated procedurally and packed into the GLB, because
# Blender procedural shader nodes are not exported to glTF.
# ---------------------------------------------------------------------------
def _smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def _blur(array, passes=2):
    for _ in range(passes):
        array = (array + np.roll(array, 1, 0) + np.roll(array, -1, 0)
                 + np.roll(array, 1, 1) + np.roll(array, -1, 1)) / 5.0
    return array


def _png_chunk(chunk_type, payload):
    return (
        struct.pack(">I", len(payload))
        + chunk_type
        + payload
        + struct.pack(">I", zlib.crc32(chunk_type + payload) & 0xFFFFFFFF)
    )


def _write_png_from_array(pixel_array, filepath):
    """Write an RGB/RGBA float array as an sRGB PNG without Blender's image writer."""
    pixels = np.asarray(pixel_array, dtype=np.float32)
    if pixels.ndim != 3 or pixels.shape[2] not in (3, 4):
        raise RuntimeError(f"Unexpected generated texture array shape: {pixels.shape}")
    height, width, channels = pixels.shape
    if width <= 0 or height <= 0 or not np.isfinite(pixels).all():
        raise RuntimeError("Generated texture array is empty or contains non-finite values")
    rgba = np.clip(pixels, 0.0, 1.0)
    if channels == 3:
        rgba = np.concatenate(
            (rgba, np.ones((height, width, 1), dtype=np.float32)), axis=2
        )
    rgb = rgba[..., :3]
    srgb = np.where(
        rgb <= 0.0031308,
        rgb * 12.92,
        1.055 * np.power(np.maximum(rgb, 0.0), 1.0 / 2.4) - 0.055,
    )
    encoded = np.concatenate((np.clip(srgb, 0.0, 1.0), rgba[..., 3:4]), axis=2)
    byte_pixels = np.rint(encoded * 255.0).astype(np.uint8)
    raw = b"".join(b"\x00" + row.tobytes() for row in byte_pixels[::-1])
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    png = (
        b"\x89PNG\r\n\x1a\n"
        + _png_chunk(b"IHDR", ihdr)
        + _png_chunk(b"IDAT", zlib.compress(raw, level=9))
        + _png_chunk(b"IEND", b"")
    )
    filepath.write_bytes(png)


def _save_generated_image(image, name, source_pixels=None):
    texture_dir = Path(__file__).resolve().parents[1] / "build" / "avatar_textures"
    texture_dir.mkdir(parents=True, exist_ok=True)
    filepath = texture_dir / (name.lower().replace(" ", "_") + ".png")

    if source_pixels is None:
        source_pixels = np.empty(len(image.pixels), dtype=np.float32)
        image.pixels.foreach_get(source_pixels)
        source_pixels = source_pixels.reshape(image.size[1], image.size[0], image.channels)
    source_max = float(np.asarray(source_pixels)[..., :3].max())
    if not np.isfinite(source_pixels).all() or source_max < 0.01:
        raise RuntimeError(f"Generated texture {name!r} has no visible finite RGB pixels")

    # Encode from the original NumPy source. Blender's generated-image pixel
    # buffer was observed as zeroed for the second texture in headless CI.
    _write_png_from_array(source_pixels, filepath)
    packed_image = bpy.data.images.load(str(filepath), check_existing=False)
    packed_image.colorspace_settings.name = "sRGB"
    decoded_max = _image_rgb_max(packed_image)
    if decoded_max < 0.01:
        file_size = filepath.stat().st_size if filepath.exists() else 0
        bpy.data.images.remove(packed_image)
        raise RuntimeError(
            f"Persisted texture {name!r} is blank after direct PNG encoding "
            f"(source_rgb_max={source_max:.4f}, file_size={file_size} bytes)"
        )

    packed_image.pack()
    bpy.data.images.remove(image)
    print(
        f"Texture verified: {name} "
        f"(source_rgb_max={source_max:.4f}, decoded_rgb_max={decoded_max:.4f}, "
        f"{filepath.stat().st_size} bytes)"
    )
    return packed_image


def _image_rgb_max(image):
    pixels = np.empty(len(image.pixels), dtype=np.float32)
    image.pixels.foreach_get(pixels)
    channels = int(image.channels)
    if channels not in (3, 4) or pixels.size == 0 or pixels.size % channels:
        return 0.0
    return float(pixels.reshape(-1, channels)[:, :3].max())


def _image_from_array(name, rgb):
    height, width, _ = rgb.shape
    rgba = np.ones((height, width, 4), dtype=np.float32)
    if not np.isfinite(rgb).all() or float(np.max(rgb)) < 0.01:
        raise RuntimeError(f"Source RGB array for {name!r} is empty or invalid")
    rgba[..., :3] = np.clip(rgb, 0.0, 1.0)
    image = bpy.data.images.new(name, width=width, height=height, alpha=False)
    image.pixels.foreach_set(rgba.ravel().tolist())
    image.colorspace_settings.name = "sRGB"
    image.update()
    return _save_generated_image(image, name, rgb)


def make_iris_image(size=256):
    """Grey-blue iris: radial fibres, cool collarette, crypts and a dark limbal ring."""
    rng = np.random.default_rng(11)
    axis = np.linspace(-1.0, 1.0, size)
    u, v = np.meshgrid(axis, axis)
    r = np.sqrt(u * u + v * v)
    theta = np.arctan2(v, u)
    fibre = np.zeros_like(r)
    for _ in range(7):
        fibre += np.sin(theta * rng.integers(9, 38) + rng.uniform(0, 6.283)
                        + rng.uniform(-1.5, 1.5) * r * 3.0)
    fibre = np.clip(0.5 + fibre / 7.0 * 1.1, 0.0, 1.0)
    amber = np.array([0.66, 0.76, 0.84])
    olive = np.array([0.40, 0.53, 0.65])
    brown = np.array([0.10, 0.15, 0.22])
    t_out = _smoothstep(0.50, 0.70, r)[..., None]
    base = amber * (1.0 - t_out) + olive * t_out
    t_edge = _smoothstep(0.72, 0.92, r)[..., None]
    base = base * (1.0 - t_edge) + brown * t_edge
    base = base * (0.85 + 0.55 * fibre[..., None])
    ring = np.exp(-((r - 0.64) / 0.035) ** 2)[..., None] * 0.30
    base = base + np.array([0.76, 0.84, 0.92]) * ring
    noise = np.zeros_like(r)
    for _ in range(6):
        noise += np.sin(u * rng.uniform(5, 13) + v * rng.uniform(5, 13) + rng.uniform(0, 6.283))
    noise = 0.5 + noise / 12.0
    crypts = _smoothstep(0.62, 0.78, noise) * _smoothstep(0.50, 0.58, r) \
        * (1.0 - _smoothstep(0.80, 0.90, r))
    base = base * (1.0 - 0.45 * crypts[..., None])
    base = base * (0.55 + 0.45 * _smoothstep(0.44, 0.54, r))[..., None]
    limbal = _smoothstep(0.86, 0.99, r)[..., None]
    base = base * (1.0 - limbal) + np.array([0.075, 0.105, 0.15]) * limbal
    return _image_from_array("Iris grey-blue albedo", base)


def make_sclera_image(size=256):
    """Ivory sclera with soft corner redness, lid shadow and fine capillaries."""
    rng = np.random.default_rng(23)
    axis = np.linspace(-1.0, 1.0, size)
    u, v = np.meshgrid(axis, axis)
    base = np.array([0.915, 0.905, 0.885])
    tint = np.array([0.90, 0.70, 0.68])
    edge = (np.clip(np.abs(u), 0.0, 1.0) ** 3 * 0.55)[..., None]
    color = base * (1.0 - edge) + tint * edge
    shade = _smoothstep(0.30, 1.0, v) * 0.24 + _smoothstep(0.55, 1.0, -v) * 0.10
    color = color * (1.0 - shade[..., None])
    canvas = np.zeros((size, size))
    steps = int(size * 0.22)
    for _ in range(16):
        px = rng.choice([-1.0, 1.0]) * rng.uniform(0.78, 0.98)
        py = rng.uniform(-0.55, 0.55)
        angle = np.arctan2(-py * 0.5, -px) + rng.normal(0, 0.35)
        for step in range(steps):
            angle += rng.normal(0, 0.18)
            px += np.cos(angle) * 0.006
            py += np.sin(angle) * 0.006
            ix = int((px + 1.0) / 2.0 * (size - 1))
            iy = int((py + 1.0) / 2.0 * (size - 1))
            if 0 <= ix < size and 0 <= iy < size:
                canvas[iy, ix] = max(canvas[iy, ix], 1.0 - step / steps)
    veins = np.clip(_blur(canvas, 1) * 2.2, 0.0, 1.0)[..., None] * 0.28
    color = color * (1.0 - veins) + np.array([0.70, 0.22, 0.22]) * veins
    return _image_from_array("Sclera ivory albedo", color)


def textured_material(name, image, roughness, coat=0.0):
    mat = material(name, (1.0, 1.0, 1.0), roughness)
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    shader = nodes.get("Principled BSDF")
    texture = nodes.new("ShaderNodeTexImage")
    texture.image = image
    texture.interpolation = "Linear"
    links.new(texture.outputs["Color"], shader.inputs["Base Color"])
    if coat and "Coat Weight" in shader.inputs:
        shader.inputs["Coat Weight"].default_value = coat
        shader.inputs["Coat Roughness"].default_value = 0.03
    return mat


def project_front_uv(obj, scale):
    """Planar front projection so the painted texture sits on the visible face."""
    mesh = obj.data
    if not mesh.uv_layers:
        mesh.uv_layers.new(name="UVMap")
    layer = mesh.uv_layers.active
    for loop in mesh.loops:
        co = mesh.vertices[loop.vertex_index].co
        layer.data[loop.index].uv = (0.5 + co.x / (2.0 * scale[0]), 0.5 + co.z / (2.0 * scale[2]))


SCLERA = textured_material("Wet sclera", make_sclera_image(), 0.12, coat=0.55)
IRIS_TEX = textured_material("Brown iris with amber limbal ring", make_iris_image(), 0.14, coat=0.35)

CORNEA = material("Clear cornea", (1.0, 1.0, 1.0), 0.03)
_cornea_shader = CORNEA.node_tree.nodes.get("Principled BSDF")
if _cornea_shader:
    _cornea_shader.inputs["Alpha"].default_value = 0.10
    if "IOR" in _cornea_shader.inputs:
        _cornea_shader.inputs["IOR"].default_value = 1.376
for _attr, _value in (("blend_method", "BLEND"), ("surface_render_method", "BLENDED"),
                      ("use_backface_culling", True)):
    try:
        setattr(CORNEA, _attr, _value)
    except (AttributeError, TypeError):
        pass

EYE_LIGHT = material("Eye highlight", (1.0, 1.0, 1.0), 0.05)
_light_shader = EYE_LIGHT.node_tree.nodes.get("Principled BSDF")
if _light_shader and "Emission Strength" in _light_shader.inputs:
    _light_shader.inputs["Emission Color"].default_value = (1.0, 1.0, 1.0, 1.0)
    _light_shader.inputs["Emission Strength"].default_value = 0.8
CARUNCLE = material("Caruncle tissue", (0.60, 0.27, 0.27), 0.38)
LASH = material("Eyelash black-brown", (0.025, 0.012, 0.008), 0.45)


def _polyline_point(points, t):
    lengths = [(Vector(points[i + 1]) - Vector(points[i])).length for i in range(len(points) - 1)]
    target = t * sum(lengths)
    for i, seg in enumerate(lengths):
        if target <= seg or i == len(lengths) - 1:
            f = 0.0 if seg == 0 else min(1.0, target / seg)
            return Vector(points[i]).lerp(Vector(points[i + 1]), f)
        target -= seg


def build_lashes(name, center, upper_points, lower_points, side, eye_side_sign):
    """Tapered lash cones in one mesh; origin at the eye centre so blink squash closes them."""
    rng = np.random.default_rng(31 if side == "L" else 32)
    bm = bmesh.new()
    center = Vector(center)
    for points, count, base_len, upper in ((upper_points, 20, 0.017, True), (lower_points, 9, 0.007, False)):
        for i in range(count):
            t = (i + 0.5) / count
            point = _polyline_point(points, t)
            lateral = (point.x - center.x) / 0.105
            outer = max(0.0, lateral * eye_side_sign)
            d = Vector((lateral * 0.35 + eye_side_sign * 0.25 * outer, -0.70, 0.55 if upper else -0.45))
            d.normalize()
            length = base_len * (0.55 + 0.45 * math.sin(math.pi * t)) * (1.0 + 0.25 * outer) \
                * rng.uniform(0.86, 1.14)
            local = point - center
            matrix = Matrix.Translation(local + d * (length / 2.0)) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4()
            bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=5,
                                  radius1=0.0017, radius2=0.0004, depth=length, matrix=matrix)
    mesh = bpy.data.meshes.new(name + "Mesh")
    bm.to_mesh(mesh)
    bm.free()
    for polygon in mesh.polygons:
        polygon.use_smooth = True
    mesh.materials.append(LASH)
    obj = bpy.data.objects.new(name, mesh)
    obj.location = center
    bpy.context.collection.objects.link(obj)
    return obj


blink_components = {"L": [], "R": []}
for side, x, eye_bone in (("L", -0.205, "Eye.L"), ("R", 0.205, "Eye.R")):
    eye = uv_sphere("EyeWhite." + side, (x, -0.340, 2.035), (0.105, 0.050, 0.063), SCLERA)
    project_front_uv(eye, (0.105, 0.050, 0.063))
    skin_to(eye, eye_bone)
    add_eye_blink_morphs(eye, side)
    blink_components[side].append(eye)
    iris = uv_sphere("BrownIris." + side, (x, -0.385, 2.035), (0.047, 0.019, 0.047), IRIS_TEX)
    project_front_uv(iris, (0.047, 0.019, 0.047))
    skin_to(iris, eye_bone)
    add_eye_blink_morphs(iris, side)
    blink_components[side].append(iris)
    pupil = uv_sphere("Pupil." + side, (x, -0.397, 2.035), (0.016, 0.007, 0.020), PUPIL)
    skin_to(pupil, eye_bone)
    add_eye_blink_morphs(pupil, side)
    pupil_basis = pupil.data.shape_keys.key_blocks["Basis"]
    pupil_dilate = pupil.shape_key_add(name="pupilDilate")
    for vertex_index in range(len(pupil.data.vertices)):
        pupil_dilate.data[vertex_index].co = pupil_basis.data[vertex_index].co * 1.55
    blink_components[side].append(pupil)
    cornea = uv_sphere("Gloss_Cornea." + side, (x, -0.382, 2.035), (0.050, 0.022, 0.050), CORNEA, 40, 24)
    skin_to(cornea, eye_bone)
    add_eye_blink_morphs(cornea, side)
    blink_components[side].append(cornea)
    catchlight = uv_sphere("EyeCatchlight." + side, (x-0.014, -0.407, 2.054), (0.008, 0.004, 0.010), EYE_LIGHT, 20, 12)
    skin_to(catchlight, eye_bone)
    # Eyebrows are supplied by the projected strand groom below; do not add a second floating capsule brow.
    upper_lid = eyelid_arc("UpperEyelid." + side, [
        (x-0.105, -0.391, 2.035), (x-0.055, -0.405, 2.087),
        (x, -0.410, 2.098), (x+0.055, -0.405, 2.087),
        (x+0.105, -0.391, 2.035)
    ], 0.010, SKIN)
    skin_to(upper_lid, "Head")
    add_zone_morphs(upper_lid, [
        ("upperEyelidRaise" + side, 0.000, -0.004, 0.012),
        ("upperEyelidLower" + side, 0.000, 0.003, -0.012),
        ("upperEyelidTighten" + side, 0.000, -0.002, 0.006),
        ("upperEyelidRelax" + side, 0.000, 0.002, -0.004),
    ])
    lower_lid = eyelid_arc("LowerEyelid." + side, [
        (x-0.098, -0.389, 2.030), (x-0.05, -0.401, 1.990),
        (x, -0.405, 1.982), (x+0.05, -0.401, 1.990),
        (x+0.098, -0.389, 2.030)
    ], 0.007, SKIN)
    skin_to(lower_lid, "Head")
    add_zone_morphs(lower_lid, [
        ("lowerEyelidRaise" + side, 0.000, -0.003, 0.010),
        ("lowerEyelidLower" + side, 0.000, 0.003, -0.010),
        ("lowerEyelidTighten" + side, 0.000, -0.002, 0.005),
        ("lowerEyelidRelax" + side, 0.000, 0.002, -0.004),
    ])
    eye_side_sign = -1.0 if side == "L" else 1.0
    lashes = build_lashes(
        "Gloss_Lashes." + side, (x, -0.400, 2.035),
        [(x-0.105, -0.391, 2.035), (x-0.055, -0.405, 2.087), (x, -0.410, 2.098),
         (x+0.055, -0.405, 2.087), (x+0.105, -0.391, 2.035)],
        [(x-0.098, -0.389, 2.030), (x-0.05, -0.401, 1.990), (x, -0.405, 1.982),
         (x+0.05, -0.401, 1.990), (x+0.098, -0.389, 2.030)],
        side, eye_side_sign)
    skin_to(lashes, eye_bone)
    add_eye_blink_morphs(lashes, side)
    blink_components[side].append(lashes)
    caruncle = uv_sphere("Gloss_Caruncle." + side, (x - eye_side_sign * 0.098, -0.382, 2.026),
                         (0.013, 0.011, 0.016), CARUNCLE, 16, 10)
    skin_to(caruncle, "Head")

nose_bridge = uv_sphere("NoseBridge_Morphs", (0, -0.382, 1.985), (0.038, 0.040, 0.105), SKIN)
# Sculpt the bridge from a primitive volume into a tapered anatomical transition:
# narrower at the radix, gently broader toward the nasal tip, with a flatter profile.
for vertex in nose_bridge.data.vertices:
    z_norm = max(-1.0, min(1.0, vertex.co.z / 0.105))
    width_factor = 0.72 + 0.28 * ((z_norm + 1.0) * 0.5)
    vertex.co.x *= width_factor
    vertex.co.y *= 0.92 + 0.08 * (1.0 - abs(z_norm))
nose_bridge.data.update()
skin_to(nose_bridge, "Head")
add_zone_morphs(nose_bridge, [
    ("noseBridgeCompress", 0.000, 0.004, -0.010),
    ("noseBridgeStretch", 0.000, -0.004, 0.010),
    ("noseBridgeNarrow", -0.008, 0.000, 0.000),
])
nose = uv_sphere("NoseTip_Morphs", (0, -0.435, 1.925), (0.060, 0.061, 0.052), SKIN)
# Shape the tip into a soft triangular/alar transition rather than a round bead.
for vertex in nose.data.vertices:
    z_norm = max(-1.0, min(1.0, vertex.co.z / 0.052))
    x_norm = abs(vertex.co.x) / 0.060
    vertex.co.x *= 0.78 + 0.22 * (1.0 - abs(z_norm))
    vertex.co.y *= 1.0 + 0.18 * (1.0 - x_norm) * (1.0 - abs(z_norm))
nose.data.update()
skin_to(nose, "Head")
add_zone_morphs(nose, [
    ("noseWrinkleLeft", -0.010, 0.000, 0.004),
    ("noseWrinkleRight", 0.010, 0.000, 0.004),
    ("noseSneerLeft", -0.014, -0.006, 0.008),
    ("noseSneerRight", 0.014, -0.006, 0.008),
    ("noseTipRaise", 0.000, -0.006, 0.014),
    ("noseTipLower", 0.000, 0.004, -0.010),
    ("nostrilFlareLeft", -0.012, 0.000, 0.000),
    ("nostrilFlareRight", 0.012, 0.000, 0.000),
])
for side, sign in (("L", -1), ("R", 1)):
    nostril = uv_sphere("NostrilShadow." + side, (sign*0.036, -0.472, 1.905), (0.014, 0.008, 0.009), LIPS, 24, 16)
    skin_to(nostril, "Head")
mouth = uv_sphere("MouthInterior", (0, -0.386, 1.814), (0.088, 0.014, 0.036), MOUTH_INNER)
skin_to(mouth, "Head")
bpy.context.view_layer.objects.active = mouth
mouth.shape_key_add(name="Basis")
open_mouth = mouth.shape_key_add(name="jawOpen")
for index, vertex in enumerate(mouth.data.vertices):
    if vertex.co.z < 0:
        open_mouth.data[index].co.z -= 0.024
    else:
        open_mouth.data[index].co.z += 0.018
upper_lip = uv_sphere("UpperLip", (0, -0.405, 1.835), (0.098, 0.018, 0.019), LIPS)
# Subtle cupid's-bow peaks and tapered mouth corners; keep the lip attached to the face.
for vertex in upper_lip.data.vertices:
    x_norm = min(1.0, abs(vertex.co.x) / 0.115)
    peak = math.exp(-((abs(vertex.co.x) - 0.034) / 0.018) ** 2)
    vertex.co.z += 0.0045 * peak * max(0.0, 1.0 - x_norm)
    vertex.co.z *= 1.0 - 0.38 * x_norm * x_norm
upper_lip.data.update()
skin_to(upper_lip, "Head")
lower_lip = uv_sphere("LowerLip", (0, -0.408, 1.795), (0.092, 0.018, 0.020), LIPS)
# The lower vermilion is fuller at its center and blends into narrow corners.
for vertex in lower_lip.data.vertices:
    x_norm = min(1.0, abs(vertex.co.x) / 0.105)
    vertex.co.z *= 1.0 - 0.42 * x_norm * x_norm
    vertex.co.y *= 0.92 + 0.08 * (1.0 - x_norm)
lower_lip.data.update()
skin_to(lower_lip, "Jaw")
def add_smile_corner_morphs(obj):
    """Lift and slightly pull outward the lip corner for each unilateral smile."""
    bpy.context.view_layer.objects.active = obj
    if not obj.data.shape_keys:
        obj.shape_key_add(name="Basis")
    max_x = max(abs(vertex.co.x) for vertex in obj.data.vertices)
    for side_name, sign in (("Left", -1.0), ("Right", 1.0)):
        key = obj.shape_key_add(name="mouthSmile" + side_name)
        for index, vertex in enumerate(obj.data.vertices):
            x, y, z = vertex.co
            side_weight = min(1.0, max(0.0, (sign * x / max_x - 0.28) / 0.58))
            front_weight = min(1.0, max(0.0, (-y - 0.004) / 0.018))
            weight = side_weight * front_weight
            key.data[index].co.z += 0.045 * weight
            key.data[index].co.x += sign * 0.010 * weight
            key.data[index].co.y -= 0.006 * weight

add_smile_corner_morphs(upper_lip)
add_smile_corner_morphs(lower_lip)

add_zone_morphs(upper_lip, [
    ("upperLipRaiseLeft", -0.010, -0.006, 0.020),
    ("upperLipRaiseRight", 0.010, -0.006, 0.020),
    ("upperLipSneerLeft", -0.018, -0.004, 0.014),
    ("upperLipSneerRight", 0.018, -0.004, 0.014),
    ("upperLipPress", 0.000, 0.010, -0.010),
    ("upperLipPucker", 0.000, -0.018, 0.000),
])
add_zone_morphs(lower_lip, [
    ("lowerLipRaise", 0.000, -0.004, 0.018),
    ("lowerLipDepress", 0.000, 0.000, -0.018),
    ("lowerLipOut", 0.000, -0.018, 0.000),
    ("lowerLipIn", 0.000, 0.014, 0.000),
    ("lowerLipPressLeft", -0.012, 0.006, 0.000),
    ("lowerLipPressRight", 0.012, 0.006, 0.000),
])

# Dedicated jaw component: independent from the lip meshes and face controls.
jaw = uv_sphere("Jaw_Morphs", (0, -0.372, 1.735), (0.190, 0.012, 0.078), SKIN, 48, 24)
skin_to(jaw, "Jaw")
add_zone_morphs(jaw, [
    ("jawOpen", 0.000, 0.012, -0.045),
    ("jawForward", 0.000, -0.025, 0.000),
    ("jawLeft", -0.025, 0.000, 0.000),
    ("jawRight", 0.025, 0.000, 0.000),
    ("jawClench", 0.000, 0.000, 0.012),
    ("jawShiftLeft", -0.014, 0.000, -0.004),
    ("jawShiftRight", 0.014, 0.000, -0.004),
])

# ---------------------------------------------------------------------------
# Oral anatomy: teeth, gums and tongue.
#
# The face is a stack of thin surface components, so the oral parts sit just in
# front of the skin surface (y ~ -0.39) and behind the lips. Every part that
# follows the jaw carries its own "jawOpen" morph target. Names deliberately
# sort after "Face_Morphs" so the Balsam morph indices bound in
# tools/bind_balsam_avatar_morphs.py (morphTarget102..116) do not shift.
# ---------------------------------------------------------------------------
ARCH_CURVE = 2.5          # how fast the dental arch recedes away from the lips
# Tuning block: the lips are solid ellipsoids (see UpperLip/LowerLip), so teeth sit
# inside their volume while the mouth is closed and are revealed as the lips part.
# Upper edge hangs below the upper lip; the lower crowns start at the lower lip's
# top so that the lower lip can drop further than the lower teeth and expose them.
UPPER_EDGE_Z = 1.800      # biting edge of the upper incisors
LOWER_EDGE_Z = 1.822      # top (biting edge) of the lower incisors
UPPER_FRONT_Y = -0.412    # in front of the dark MouthInterior patch (front ~ -0.404)
LOWER_FRONT_Y = -0.411
JAW_DROP = -0.075         # same travel as the skin jawOpen morph
LOWER_LIP_DROP = -0.105   # lip travels further than the teeth so they show
UPPER_GUM_Z = UPPER_EDGE_Z + 0.040
LOWER_GUM_Z = LOWER_EDGE_Z - 0.033

# (name, width, depth, height, edge_offset_z)
UPPER_SIDE = [
    ("central", 0.036, 0.022, 0.044, 0.000),
    ("lateral", 0.028, 0.020, 0.038, 0.002),
    ("canine", 0.032, 0.026, 0.042, -0.001),
    ("premolar", 0.030, 0.028, 0.034, 0.003),
]
LOWER_SIDE = [
    ("central", 0.027, 0.018, 0.036, 0.000),
    ("lateral", 0.030, 0.019, 0.037, -0.001),
    ("canine", 0.031, 0.024, 0.040, 0.000),
    ("premolar", 0.030, 0.027, 0.032, -0.002),
]


def build_tooth_arch(name, specs, front_y, edge_z, upper):
    """Build one dental arch as a single smooth mesh of individual crowns."""
    bm = bmesh.new()
    for side in (-1, 1):
        x_edge = 0.0
        for index, (_, width, depth, height, edge_offset) in enumerate(specs):
            hx, hy, hz = width / 2.0, depth / 2.0, height / 2.0
            center_x = x_edge + hx * 0.94
            x_edge += width * 0.94
            center_y = front_y + hy + ARCH_CURVE * center_x * center_x
            flat = 0.82 * hz
            if upper:
                center_z = edge_z + edge_offset + flat
            else:
                center_z = edge_z + edge_offset - flat
            yaw = math.atan(2.0 * ARCH_CURVE * center_x) * side
            # Tiny deterministic irregularity so the smile does not look cloned.
            wobble = math.radians(((index * 5 + (3 if side > 0 else 0)) % 7 - 3) * 0.9)
            matrix = (
                Matrix.Translation((side * center_x, center_y, center_z))
                @ Matrix.Rotation(yaw, 4, "Z")
                @ Matrix.Rotation(wobble, 4, "Y")
                @ Matrix.Diagonal((hx, hy, hz, 1.0))
            )
            result = bmesh.ops.create_uvsphere(bm, u_segments=20, v_segments=12, radius=1.0, matrix=matrix)
            for vert in result["verts"]:
                local = matrix.inverted() @ vert.co
                # Flatten the biting edge so incisors read as chisel-shaped crowns.
                if upper and local.z < -0.82:
                    local.z = -0.82
                elif (not upper) and local.z > 0.82:
                    local.z = 0.82
                vert.co = matrix @ local
    mesh = bpy.data.meshes.new(name + "Mesh")
    bm.to_mesh(mesh)
    bm.free()
    for polygon in mesh.polygons:
        polygon.use_smooth = True
    mesh.materials.append(TEETH)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    return obj


def add_uniform_morph(obj, name, dx, dy, dz):
    bpy.context.view_layer.objects.active = obj
    if not obj.data.shape_keys:
        obj.shape_key_add(name="Basis")
    key = obj.shape_key_add(name=name)
    for index in range(len(obj.data.vertices)):
        key.data[index].co += Vector((dx, dy, dz))


def arch_points(front_y, z, half_width, count=9, inset=0.004):
    points = []
    for i in range(count):
        x = -half_width + (2.0 * half_width) * i / (count - 1)
        points.append((x, front_y + inset + ARCH_CURVE * x * x, z))
    return points


upper_teeth = build_tooth_arch("Teeth_Upper", UPPER_SIDE, UPPER_FRONT_Y, UPPER_EDGE_Z, True)
skin_to(upper_teeth, "Head")

lower_teeth = build_tooth_arch("Teeth_Lower", LOWER_SIDE, LOWER_FRONT_Y, LOWER_EDGE_Z, False)
skin_to(lower_teeth, "Jaw")
add_uniform_morph(lower_teeth, "jawOpen", 0.0, 0.0, JAW_DROP)
# When the tongue protrudes, retract the lower dental arch slightly behind it.
# This prevents the lower incisors/canines from visually intersecting the tongue.
lower_teeth_tongue_out = lower_teeth.shape_key_add(name="tongueOut")
for vertex in lower_teeth_tongue_out.data:
    vertex.co += Vector((0.0, 0.032, -0.014))

upper_gum = eyelid_arc("Gum_Upper", arch_points(UPPER_FRONT_Y, UPPER_GUM_Z, 0.095), 0.011, GUM)
skin_to(upper_gum, "Head")
lower_gum = eyelid_arc("Gum_Lower", arch_points(LOWER_FRONT_Y, LOWER_GUM_Z, 0.090), 0.010, GUM)
skin_to(lower_gum, "Jaw")
add_uniform_morph(lower_gum, "jawOpen", 0.0, 0.0, JAW_DROP)

# Tongue: a soft, flattened body resting behind the lower teeth. The tip is
# weighted by how far forward each vertex lies, so one mesh can stick out,
# lift, drop, curl and move sideways without extra bones.
TONGUE_CENTER = (0.0, -0.365, 1.770)
TONGUE_RADII = (0.038, 0.018, 0.009)
tongue = uv_sphere("Tongue_Morphs", TONGUE_CENTER, TONGUE_RADII, TONGUE, 32, 20)
skin_to(tongue, "Jaw")
bpy.context.view_layer.objects.active = tongue
tongue.shape_key_add(name="Basis")
TONGUE_MORPHS = {
    # name: (dx, dy, dz, tip_weighted)
    "jawOpen": (0.0, 0.0, JAW_DROP * 0.75, False),
    "tongueOut": (0.0, -0.035, -0.010, True),
    "tongueUp": (0.0, -0.002, 0.012, True),
    "tongueDown": (0.0, 0.000, -0.012, True),
    "tongueCurl": (0.0, 0.006, 0.016, True),
    "tongueLeft": (-0.014, -0.004, 0.0, True),
    "tongueRight": (0.014, -0.004, 0.0, True),
}
for morph_name, (dx, dy, dz, tip_weighted) in TONGUE_MORPHS.items():
    key = tongue.shape_key_add(name=morph_name)
    for index, vertex in enumerate(tongue.data.vertices):
        weight = 1.0
        if tip_weighted:
            weight = max(0.0, min(1.0, -vertex.co.y / TONGUE_RADII[1])) ** 1.3
        key.data[index].co += Vector((dx, dy, dz)) * weight

# Lips follow the jaw too, otherwise the teeth would open behind closed lips.
add_zone_morphs(upper_lip, [("jawOpen", 0.0, 0.0, 0.008)])
add_zone_morphs(lower_lip, [("jawOpen", 0.0, 0.0, LOWER_LIP_DROP)])

# Philtrum / subnasal area and cheek pads have their own expression channels.
philtrum = uv_sphere("Philtrum_Morphs", (0, -0.399, 1.866), (0.026, 0.006, 0.026), SKIN, 32, 20)
skin_to(philtrum, "Head")
add_zone_morphs(philtrum, [
    ("philtrumRaise", 0.000, -0.004, 0.012),
    ("philtrumCompress", 0.000, 0.004, -0.008),
    ("subnasalSneerLeft", -0.010, -0.003, 0.008),
    ("subnasalSneerRight", 0.010, -0.003, 0.008),
])

for side, sign in (("L", -1), ("R", 1)):
    cheek = uv_sphere("Cheek_Morphs." + side, (sign*0.255, -0.330, 1.875), (0.055, 0.006, 0.034), SKIN, 40, 24)
    skin_to(cheek, "Head")
    add_zone_morphs(cheek, [
        ("cheekRaise" + side, 0.000, -0.006, 0.022),
        ("cheekSquint" + side, 0.000, -0.003, 0.014),
        ("cheekPuff" + ("Left" if side == "L" else "Right"), sign*0.018, -0.014, 0.000),
        ("cheekSuck" + side, -sign*0.012, 0.012, -0.004),
    ])


for side, sign in (("L", -1), ("R", 1)):
    ear = uv_sphere("Ear." + side, (sign*0.445, -0.005, 1.98), (0.105, 0.105, 0.17), SKIN)
    skin_to(ear, "Head")
    inner_ear = uv_sphere("EarInner." + side, (sign*0.505, -0.083, 1.985), (0.043, 0.035, 0.095), LIPS)
    skin_to(inner_ear, "Head")

# Compact scalp underlayer plus minimal rig-compatible fringe guides.
# The visible hairstyle is built by layered strand cards, not smooth ellipsoids.
cap = uv_sphere("HairCap", (0, 0.055, 2.30), (0.455, 0.390, 0.340), HAIR)
skin_to(cap, "Head")
front = uv_sphere("FrontFringe", (0, -0.365, 2.275), (0.205, 0.070, 0.055), HAIR)
skin_to(front, "Hair.Front.01")
front2 = capsule("FrontLock02", (-0.025, -0.414, 2.245), (0.025, -0.414, 2.115), 0.026, HAIR)
skin_to(front2, "Hair.Front.02")
for side, sign, bn in (("L", -1, "Hair.Side.L.01"), ("R", 1, "Hair.Side.R.01")):
    lock = uv_sphere("LongHair." + side, (sign*0.43, 0.055, 1.83), (0.14, 0.19, 0.66), HAIR)
    lock.rotation_euler[1] = sign * math.radians(7)
    skin_to(lock, bn)
    tip = uv_sphere("HairTip." + side, (sign*0.45, 0.035, 1.27), (0.13, 0.17, 0.20), HAIR)
    skin_to(tip, bn)
    for strand_index in range(2):
        strand = capsule(
            "HairStrand." + side + "." + str(strand_index + 1),
            (sign*(0.39 + strand_index*0.055), -0.105, 2.12),
            (sign*(0.46 + strand_index*0.055), -0.105, 1.55 - strand_index*0.10),
            0.018, HAIR_LIGHT, vertices=16
        )
        skin_to(strand, bn)

# ---------------------------------------------------------------------------
# Realistic hair: tapered strand cards with a painted strand texture
# (alpha-cut), skinned along bone chains so runtime physics can sway them.
# The original volumes above stay as the dense scalp/under-layer.
# ---------------------------------------------------------------------------
def make_hair_card_image(width=128, height=256):
    """RGBA strand texture: row 0 is the root (v=0), the last row is the tip."""
    rng = np.random.default_rng(5)
    strands = 40
    u = (np.arange(width) + 0.5) / width
    v = (np.arange(height) + 0.5) / height
    uu, vv = np.meshgrid(u, v)
    index = np.floor(uu * strands).astype(int)
    frac = uu * strands - index
    brightness = rng.uniform(0.72, 1.28, strands)[index]
    length = rng.uniform(0.80, 1.0, strands)[index]
    jitter = rng.normal(0.0, 0.015, strands)[index]
    profile = np.abs(frac - 0.5) < 0.40
    centre = np.abs(uu - 0.5) < 0.26
    alpha = ((profile | centre) & (vv < length + jitter)).astype(np.float32)
    base = np.array([0.76, 0.79, 0.84])
    sheen = np.exp(-((vv - 0.38) / 0.13) ** 2)[..., None] * 0.42
    root_dark = (0.62 + 0.38 * _smoothstep(0.0, 0.22, vv))[..., None]
    tip_warm = _smoothstep(0.65, 1.0, vv)[..., None] * np.array([0.025, 0.030, 0.040])
    colour = base * brightness[..., None] * root_dark + np.array([0.90, 0.92, 0.96]) * sheen + tip_warm
    rgba = np.ones((height, width, 4), dtype=np.float32)
    rgba[..., :3] = np.clip(colour, 0.0, 1.0)
    rgba[..., 3] = alpha
    image = bpy.data.images.new("Hair strands albedo", width=width, height=height, alpha=True)
    image.pixels.foreach_set(rgba.ravel().tolist())
    image.colorspace_settings.name = "sRGB"
    image.alpha_mode = "STRAIGHT"
    return _save_generated_image(image, "Hair strands albedo", rgba)


HAIR_CARD = material("Hair strand cards", (1.0, 1.0, 1.0), 0.36)
_hair_shader = HAIR_CARD.node_tree.nodes.get("Principled BSDF")
_hair_tex = HAIR_CARD.node_tree.nodes.new("ShaderNodeTexImage")
_hair_tex.image = make_hair_card_image()
_hair_tex.interpolation = "Linear"
HAIR_CARD.node_tree.links.new(_hair_tex.outputs["Color"], _hair_shader.inputs["Base Color"])
HAIR_CARD.node_tree.links.new(_hair_tex.outputs["Alpha"], _hair_shader.inputs["Alpha"])
if "Anisotropic" in _hair_shader.inputs:
    _hair_shader.inputs["Anisotropic"].default_value = 0.55
for _attr, _value in (("blend_method", "CLIP"), ("alpha_threshold", 0.5),
                      ("surface_render_method", "DITHERED"), ("use_backface_culling", False)):
    try:
        setattr(HAIR_CARD, _attr, _value)
    except (AttributeError, TypeError):
        pass

HAIR_CAP_CENTER = Vector((0.0, 0.055, 2.30))
HAIR_CAP_RADII = (0.455 * 1.02, 0.390 * 1.02, 0.340 * 1.02)


def scalp_point(azimuth_deg, elevation_deg, sign=1.0):
    """Point on the scalp ellipsoid: azimuth 0 = front (-Y), 90 = side, 180 = back."""
    az, el = math.radians(azimuth_deg), math.radians(elevation_deg)
    rx, ry, rz = HAIR_CAP_RADII
    p = Vector((sign * rx * math.cos(el) * math.sin(az),
                HAIR_CAP_CENTER.y - ry * math.cos(el) * math.cos(az),
                HAIR_CAP_CENTER.z + rz * math.sin(el)))
    n = Vector(((p.x) / rx ** 2, (p.y - HAIR_CAP_CENTER.y) / ry ** 2, (p.z - HAIR_CAP_CENTER.z) / rz ** 2))
    return p, n.normalized()


def add_hair_card(bm, uv_layer, root, tip, facing, width, rng, rows=9, wave=0.012):
    root, tip, f = Vector(root), Vector(tip), Vector(facing).normalized()
    root = root - f * 0.012          # start slightly inside the scalp: no visible gap
    c1 = root + f * 0.10 + (tip - root) * 0.18
    c2 = tip + f * 0.035 + (root - tip) * 0.30
    points = []
    for i in range(rows):
        t = i / (rows - 1)
        points.append((1 - t) ** 3 * root + 3 * (1 - t) ** 2 * t * c1
                      + 3 * (1 - t) * t * t * c2 + t ** 3 * tip)
    phase, freq = rng.uniform(0, 6.283), rng.uniform(0.8, 1.6)
    columns = []
    for i, point in enumerate(points):
        t = i / (rows - 1)
        tangent = points[min(i + 1, rows - 1)] - points[max(i - 1, 0)]
        tangent.normalize()
        side = tangent.cross(f)
        side = Vector((1.0, 0.0, 0.0)) if side.length < 1e-4 else side.normalized()
        half = width * (1.0 - 0.82 * t ** 2.0) * 0.5
        centre = point + side * math.sin(phase + freq * 6.283 * t) * wave * t
        verts = (bm.verts.new(centre - side * half),
                 bm.verts.new(centre + f * 0.006 * (1.0 - t)),   # bowed centre line
                 bm.verts.new(centre + side * half))
        columns.append((verts, t))
    for (v_a, t_a), (v_b, t_b) in zip(columns, columns[1:]):
        for (l0, l1), (u0, u1) in (((0, 1), (0.0, 0.5)), ((1, 2), (0.5, 1.0))):
            face = bm.faces.new((v_a[l0], v_a[l1], v_b[l1], v_b[l0]))
            for loop, (uu, vv) in zip(face.loops, ((u0, t_a), (u1, t_a), (u1, t_b), (u0, t_b))):
                loop[uv_layer].uv = (uu, vv)


def build_hair_object(name, cards, stops, seed):
    """cards: list of (root, tip, facing, width). stops: [(z, bone)] top to bottom."""
    rng = np.random.default_rng(seed)
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    for root, tip, facing, width in cards:
        add_hair_card(bm, uv_layer, root, tip, facing, width, rng)
    mesh = bpy.data.meshes.new(name + "Mesh")
    bm.to_mesh(mesh)
    bm.free()
    for polygon in mesh.polygons:
        polygon.use_smooth = True
    mesh.materials.append(HAIR_CARD)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    obj.parent = rig
    modifier = obj.modifiers.new("Assistant Armature", "ARMATURE")
    modifier.object = rig
    groups = {bone_name: obj.vertex_groups.new(name=bone_name) for _, bone_name in stops}
    for vertex in mesh.vertices:
        z = vertex.co.z
        if z >= stops[0][0]:
            weights = {stops[0][1]: 1.0}
        elif z <= stops[-1][0]:
            weights = {stops[-1][1]: 1.0}
        else:
            weights = {}
            for (z0, b0), (z1, b1) in zip(stops, stops[1:]):
                if z1 <= z <= z0:
                    k = (z0 - z) / (z0 - z1)
                    weights = {b0: 1.0 - k, b1: k}
                    break
        for bone_name, weight in weights.items():
            if weight > 0.0:
                groups[bone_name].add([vertex.index], weight, "REPLACE")
    return obj


hair_rng = np.random.default_rng(2026)

# Front fringe: centre part, strands sweep to both sides above the brows.
front_cards = []
for i in range(36):
    t = i / 35.0
    az = -52.0 + 104.0 * t
    root, facing = scalp_point(az, hair_rng.uniform(34.0, 58.0))
    direction = -1.0 if (az < 0 or (abs(az) < 4 and hair_rng.random() < 0.5)) else 1.0
    reach = min(1.0, abs(az) / 40.0 + hair_rng.uniform(0.15, 0.35))
    tip_x = direction * (0.06 + 0.34 * reach)
    tip_z = 2.31 - 0.12 * abs(tip_x) / 0.40 + hair_rng.uniform(-0.02, 0.02)
    # Keep the tips just in front of the forehead surface (head ellipsoid) so
    # fringe strands never sink into the skin.
    skin_inside = max(0.02, 1.0 - (tip_x / 0.47) ** 2 - ((tip_z - 1.98) / 0.60) ** 2)
    tip = Vector((tip_x, -0.405 * math.sqrt(skin_inside) - 0.035, tip_z))
    front_cards.append((root, tip, facing, hair_rng.uniform(0.026, 0.043)))
build_hair_object("HairCards.Front", front_cards,
                  [(2.50, "Head"), (2.32, "Hair.Front.01"), (2.16, "Hair.Front.02")], 101)

# Long side hair: from the temples past the shoulders.
for side, sign in (("L", -1.0), ("R", 1.0)):
    cards = []
    for i in range(30):
        t = i / 29.0
        root, facing = scalp_point(62.0 + 88.0 * t, hair_rng.uniform(10.0, 55.0), sign)
        tip = Vector((sign * (0.47 + 0.08 * hair_rng.random()),
                      -0.06 + 0.32 * t + hair_rng.uniform(-0.03, 0.03),
                      hair_rng.uniform(1.28, 1.66)))
        cards.append((root, tip, facing, hair_rng.uniform(0.034, 0.055)))
    chain = [f"Hair.Side.{side}.0{n}" for n in (1, 2, 3)]
    build_hair_object(f"HairCards.Side.{side}", cards,
                      [(2.30, "Head"), (1.95, chain[0]), (1.65, chain[1]), (1.35, chain[2])],
                      202 if side == "L" else 203)

# Back hair: a curtain behind the neck and shoulders.
back_cards = []
for i in range(42):
    t = i / 41.0
    az = 118.0 + 124.0 * t
    root, facing = scalp_point(az, hair_rng.uniform(12.0, 52.0))
    tip = Vector((0.40 * math.sin(math.radians(az)) * hair_rng.uniform(0.7, 1.0),
                  0.33 + hair_rng.uniform(-0.03, 0.05),
                  hair_rng.uniform(1.16, 1.58)))
    back_cards.append((root, tip, facing, hair_rng.uniform(0.038, 0.062)))
build_hair_object("HairCards.Back", back_cards,
                  [(2.30, "Head"), (1.95, "Hair.Back.01"), (1.65, "Hair.Back.02"), (1.35, "Hair.Back.03")], 304)

panel = uv_sphere("UniformFrontPanel", (0, -0.277, 0.88), (0.25, 0.035, 0.48), DARK)
skin_to(panel, "Root")
panel_inset = uv_sphere("UniformPanelInset", (0, -0.305, 0.88), (0.215, 0.018, 0.43), CLOTH)
skin_to(panel_inset, "Root")
# Electric-blue jacket piping follows the front opening and shoulder seams.
for side, sign in (("L", -1), ("R", 1)):
    seam = capsule(
        "BlueJacketSeam." + side,
        (sign * 0.20, -0.315, 1.31),
        (sign * 0.43, -0.205, 1.38),
        0.012, BLUE_TRIM, vertices=16
    )
    skin_to(seam, "Root")
    shoulder = capsule(
        "BlueShoulderAccent." + side,
        (sign * 0.42, -0.19, 1.39),
        (sign * 0.61, -0.16, 1.22),
        0.010, BLUE_TRIM, vertices=16
    )
    skin_to(shoulder, "Root")

emblem = uv_sphere("AssistantEmblem", (0, -0.326, 1.12), (0.055, 0.018, 0.055), BLUE_TRIM)
skin_to(emblem, "Root")

for side, sign in (("L", -1), ("R", 1)):
    sleeve = uv_sphere("Sleeve." + side, (sign*0.49, 0.015, 1.12), (0.20, 0.24, 0.30), CLOTH)
    skin_to(sleeve, "Root")
    arm = capsule("Arm." + side, (sign*0.50, 0, 1.12), (sign*0.67, -0.01, 0.62), 0.105, SKIN)
    skin_to(arm, "Root")

# ---------------------------------------------------------------------------
# Coordinated head proportion correction (Stage 5).
# The head, facial components and scalp-root vertices share one transform.
# Long hair lengths remain outside the compressed cranial region.
# ---------------------------------------------------------------------------
HEAD_PROPORTION_SCALE = 0.95
HEAD_PROPORTION_PIVOT = Vector((0.0, 0.0, 1.80))
HEAD_DEFORM_GROUPS = {
    "Head", "Jaw", "Eye.L", "Eye.R", "Hair.Front.01", "Hair.Front.02"
}


def _head_weight_for_vertex(obj, vertex_index):
    """Return the strongest head-region influence for a mesh vertex."""
    groups = {group.index: group.name for group in obj.vertex_groups}
    weights = [
        assignment.weight
        for assignment in obj.data.vertices[vertex_index].groups
        if groups.get(assignment.group) in HEAD_DEFORM_GROUPS
    ]
    return max(weights, default=0.0)


def apply_coordinated_head_proportion_correction(scale=HEAD_PROPORTION_SCALE):
    """Scale cranial geometry, facial attachments, morphs and head pivots together.

    Vertices are transformed in world space according to their head-bone
    influence. This also contracts scalp roots on long hair cards while
    preserving the lower lengths. All shape-key coordinates receive the same
    per-vertex transform so expressions remain registered.
    """
    if not 0.85 <= scale <= 1.00:
        raise ValueError("Head proportion scale must be in the reviewed 0.85–1.00 range")
    pivot = HEAD_PROPORTION_PIVOT.copy()
    transformed_objects = []
    for obj in bpy.context.scene.objects:
        if obj.type != "MESH" or not obj.vertex_groups:
            continue
        if not any(group.name in HEAD_DEFORM_GROUPS for group in obj.vertex_groups):
            continue
        matrix_world = obj.matrix_world.copy()
        inverse_world = matrix_world.inverted()
        weights = [_head_weight_for_vertex(obj, index) for index in range(len(obj.data.vertices))]
        if not any(weight > 0.0 for weight in weights):
            continue

        def transform_coordinate(coordinate, weight):
            world = matrix_world @ Vector(coordinate)
            factor = 1.0 - (1.0 - scale) * min(1.0, max(0.0, weight))
            corrected = pivot + (world - pivot) * factor
            return inverse_world @ corrected

        for index, vertex in enumerate(obj.data.vertices):
            weight = weights[index]
            if weight > 0.0:
                vertex.co = transform_coordinate(vertex.co, weight)
        shape_keys = obj.data.shape_keys
        if shape_keys:
            for key_block in shape_keys.key_blocks:
                for index, key_vertex in enumerate(key_block.data):
                    weight = weights[index]
                    if weight > 0.0:
                        key_vertex.co = transform_coordinate(key_vertex.co, weight)
        obj.data.update()
        transformed_objects.append(obj.name)

    bpy.ops.object.mode_set(mode="OBJECT") if bpy.context.object and bpy.context.object.mode != "OBJECT" else None
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode="EDIT")
    for edit_bone in arm_data.edit_bones:
        if edit_bone.name in HEAD_DEFORM_GROUPS:
            edit_bone.head = pivot + (edit_bone.head - pivot) * scale
            edit_bone.tail = pivot + (edit_bone.tail - pivot) * scale
    bpy.ops.object.mode_set(mode="OBJECT")
    if "Face_Morphs" not in transformed_objects:
        raise RuntimeError("Coordinated head correction did not include Face_Morphs")
    return transformed_objects


HEAD_CORRECTED_OBJECTS = apply_coordinated_head_proportion_correction()


# Studio render and a short facial-expression loop for visual review.
scene = bpy.context.scene
scene.render.engine = "BLENDER_EEVEE_NEXT"
scene.render.resolution_x = 256 if PREVIEW_LITE else 384
scene.render.resolution_y = 256 if PREVIEW_LITE else 384
scene.render.resolution_percentage = 100
# Preview render: keep the 24-frame animation practical in CI.
scene.eevee.taa_render_samples = 8
scene.render.image_settings.file_format = "PNG"
scene.render.film_transparent = False
scene.world.color = (0.018, 0.032, 0.055)
scene.view_settings.view_transform = "AgX"
camera_data = bpy.data.cameras.new("AssistantPreviewCamera")
camera = bpy.data.objects.new("AssistantPreviewCamera", camera_data)
scene.collection.objects.link(camera)
camera.location = (3.15, -7.5, 2.20)
target = Vector((0.0, 0.0, 1.28))
camera.rotation_euler = (target - camera.location).to_track_quat("-Z", "Y").to_euler()
camera_data.type = "ORTHO"
camera_data.ortho_scale = 3.05
scene.camera = camera

def area_light(name, location, energy, size, color):
    data = bpy.data.lights.new(name, "AREA")
    data.energy = energy
    data.shape = "DISK"
    data.size = size
    data.color = color
    obj = bpy.data.objects.new(name, data)
    scene.collection.objects.link(obj)
    obj.location = location
    obj.rotation_euler = (target - obj.location).to_track_quat("-Z", "Y").to_euler()

area_light("Key softbox", (-3.8, -4.5, 5.2), 520, 4.0, (0.78, 0.86, 1.0))
area_light("Warm face fill", (4.0, -3.0, 2.8), 260, 3.0, (1.0, 0.78, 0.66))
area_light("Hair rim", (0.5, 2.5, 4.0), 650, 2.5, (0.55, 0.72, 1.0))
preview_dir = ROOT / "build" / "avatar_preview"
preview_dir.mkdir(parents=True, exist_ok=True)
head_keys = head.data.shape_keys.key_blocks
lower_face_keys = lower_face.data.shape_keys.key_blocks
JAW_PARTS = [lower_face, mouth, jaw, upper_lip, lower_lip, lower_teeth, lower_gum, tongue]
HAIR_SWAY = {
    "Hair.Front.01": 0.02, "Hair.Front.02": 0.03,
    "Hair.Side.L.01": 0.03, "Hair.Side.L.02": 0.05, "Hair.Side.L.03": 0.07,
    "Hair.Side.R.01": 0.03, "Hair.Side.R.02": 0.05, "Hair.Side.R.03": 0.07,
    "Hair.Back.01": 0.02, "Hair.Back.02": 0.04, "Hair.Back.03": 0.06,
}
FRAME_COUNT = 24
scene.frame_start, scene.frame_end = 1, FRAME_COUNT
preview_render_count = 0
if not SKIP_PREVIEW:
    for frame in range(1, FRAME_COUNT + 1):
        scene.frame_set(frame)
        # Preview-only hair sway (pose is reset before export): shows how the
        # bone chains bend the strand cards, without baking an animation.
        sway = math.sin(frame / FRAME_COUNT * 2.0 * math.pi * 2.0)
        for pose_name, amplitude in HAIR_SWAY.items():
            pose_bone = rig.pose.bones[pose_name]
            pose_bone.rotation_mode = "XYZ"
            pose_bone.rotation_euler = (amplitude * sway, 0.0, 0.4 * amplitude * sway)
        blink = 0.0
        if 11 <= frame <= 15:
            blink = (frame - 10) / 2.5 if frame <= 12 else (16 - frame) / 2.5
        head_keys["eyeBlinkLeft"].value = max(0.0, min(1.0, blink))
        head_keys["eyeBlinkRight"].value = max(0.0, min(1.0, blink))
        for side, morph_name in (("L", "eyeBlinkLeft"), ("R", "eyeBlinkRight")):
            for component in blink_components[side]:
                component.data.shape_keys.key_blocks[morph_name].value = max(0.0, min(1.0, blink))
        jaw_open = 0.0
        if 3 <= frame <= 9:
            jaw_open = min(1.0, (frame - 2) / 3.0) * 0.8
        elif 10 <= frame <= 12:
            jaw_open = max(0.0, 0.8 - (frame - 9) * 0.3)
        tongue_out = 0.0
        if 5 <= frame <= 9:
            tongue_out = min(1.0, (frame - 4) / 2.0)
        # Preview-only pose: not keyframed, so the exported GLB carries no baked jaw
        # animation that could fight the live jawOpen binding in the app.
        for mouth_part in JAW_PARTS:
            mouth_part.data.shape_keys.key_blocks["jawOpen"].value = jaw_open
        tongue.data.shape_keys.key_blocks["tongueOut"].value = tongue_out
        smile = 0.65 if frame >= 20 else 0.0
        lower_face_keys["mouthSmileLeft"].value = smile
        lower_face_keys["mouthSmileRight"].value = smile
        for lip in (upper_lip, lower_lip):
            lip_keys = lip.data.shape_keys.key_blocks
            lip_keys["mouthSmileLeft"].value = smile
            lip_keys["mouthSmileRight"].value = smile
        for key_name in ("eyeBlinkLeft", "eyeBlinkRight"):
            head_keys[key_name].keyframe_insert(data_path="value", frame=frame)
        for key_name in ("mouthSmileLeft", "mouthSmileRight"):
            lower_face_keys[key_name].keyframe_insert(data_path="value", frame=frame)
        if not PREVIEW_LITE or frame in (1, 8):
            scene.render.filepath = str(preview_dir / f"frame_{frame:03d}.png")
            bpy.ops.render.render(write_still=True)
            preview_render_count += 1

print(f"Rendered {preview_render_count} avatar preview frames for a {FRAME_COUNT}-frame facial loop: {preview_dir}")

if not SKIP_PREVIEW:
    # Close-up stills of the mouth for judging teeth, gums and tongue.
    close_data = bpy.data.cameras.new("MouthCloseupCamera")
    close_cam = bpy.data.objects.new("MouthCloseupCamera", close_data)
    scene.collection.objects.link(close_cam)
    close_data.type = "ORTHO"
    close_data.ortho_scale = 0.34
    close_cam.location = (0.0, -3.0, 1.80)
    close_cam.rotation_euler = (math.radians(90.0), 0.0, 0.0)
    previous_camera = scene.camera
    scene.camera = close_cam
    scene.render.resolution_x = scene.render.resolution_y = 512
    scene.frame_set(1)
    mouth_states = [
        ("neutral", 0.0, 0.0, 0.0, 0.0),
        ("smile", 0.0, 0.0, 0.0, 0.8),
        ("open", 0.8, 0.0, 0.0, 0.0),
        ("tongue_out", 0.9, 1.0, 0.0, 0.0),
        ("tongue_up", 0.9, 0.0, 1.0, 0.0),
    ]
    if PREVIEW_LITE:
        mouth_states = [state for state in mouth_states if state[0] in ("open", "tongue_out")]
        scene.render.resolution_x = scene.render.resolution_y = 256
    for state_name, jaw_value, out_value, up_value, smile_value in mouth_states:
        for mouth_part in JAW_PARTS:
            mouth_part.data.shape_keys.key_blocks["jawOpen"].value = jaw_value
        tongue_keys = tongue.data.shape_keys.key_blocks
        tongue_keys["tongueOut"].value = out_value
        tongue_keys["tongueUp"].value = up_value
        for lip in (upper_lip, lower_lip):
            lip.data.shape_keys.key_blocks["mouthSmileLeft"].value = smile_value
            lip.data.shape_keys.key_blocks["mouthSmileRight"].value = smile_value
        for key_name in ("mouthSmileLeft", "mouthSmileRight"):
            lower_face_keys[key_name].value = smile_value
        scene.render.filepath = str(preview_dir / f"mouth_{state_name}.png")
        bpy.ops.render.render(write_still=True)
    # Eye close-ups: textured iris/sclera, cornea gloss, lashes, open and blinking.
    close_data.ortho_scale = 0.75
    close_cam.location = (0.0, -3.0, 2.035)
    for state_name, blink_value in (("eyes_open", 0.0), ("eyes_blink", 1.0)):
        for eye_side, key_name in (("L", "eyeBlinkLeft"), ("R", "eyeBlinkRight")):
            for component in blink_components[eye_side]:
                component.data.shape_keys.key_blocks[key_name].value = blink_value
            head_keys[key_name].value = blink_value
        scene.render.filepath = str(preview_dir / f"{state_name}.png")
        bpy.ops.render.render(write_still=True)
    for eye_side, key_name in (("L", "eyeBlinkLeft"), ("R", "eyeBlinkRight")):
        for component in blink_components[eye_side]:
            component.data.shape_keys.key_blocks[key_name].value = 0.0
        head_keys[key_name].value = 0.0
    # Never leave closeup poses baked into the exported default weights.
    for mouth_part in JAW_PARTS:
        mouth_part.data.shape_keys.key_blocks["jawOpen"].value = 0.0
    for key_name in ("tongueOut", "tongueUp"):
        tongue.data.shape_keys.key_blocks[key_name].value = 0.0
    scene.camera = previous_camera
    scene.render.resolution_x = scene.render.resolution_y = 384
    print(f"Rendered mouth close-ups: {preview_dir}")

# The exported rest pose must be neutral: clear every preview pose.
for pose_bone in rig.pose.bones:
    pose_bone.rotation_mode = "XYZ"
    pose_bone.rotation_euler = (0.0, 0.0, 0.0)

scene.frame_set(1)
bpy.ops.object.select_all(action="DESELECT")
rig.select_set(True)
for obj in bpy.context.scene.objects:
    if obj.type == "MESH":
        obj.select_set(True)
bpy.context.view_layer.objects.active = rig
bpy.ops.export_scene.gltf(
    filepath=str(OUT),
    export_format="GLB",
    use_selection=True,
    export_skins=True,
    export_morph=True,
    export_morph_normal=False,
    export_animations=True,
    export_apply=False,
)
print(f"Exported animated AutoMindAI assistant GLB: {OUT}")
