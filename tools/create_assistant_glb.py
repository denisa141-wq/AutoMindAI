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
import bpy
import math
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[1]
script_args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
arg_parser = argparse.ArgumentParser()
arg_parser.add_argument("--output", type=Path, default=ROOT / "assets" / "automindai_assistant_female.glb")
arg_parser.add_argument("--skip-preview", action="store_true")
parsed_args = arg_parser.parse_args(script_args)
OUT = parsed_args.output.resolve()
SKIP_PREVIEW = parsed_args.skip_preview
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
    _skin_shader.inputs["Subsurface Weight"].default_value = 0.075
    _skin_shader.inputs["Subsurface Radius"].default_value = (1.0, 0.42, 0.25)
    _skin_shader.inputs["Specular IOR Level"].default_value = 0.32
if _skin_shader:
    nodes = SKIN.node_tree.nodes
    links = SKIN.node_tree.links
    texcoord = nodes.new("ShaderNodeTexCoord")
    noise = nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 185.0
    noise.inputs["Detail"].default_value = 2.0
    noise.inputs["Roughness"].default_value = 0.68
    bump = nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.075
    bump.inputs["Distance"].default_value = 0.012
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
HAIR = material("Deep chestnut brown hair", (0.105, 0.043, 0.022), 0.32, 0.02)
EYE_WHITE = material("Eye ivory", (0.92, 0.94, 0.96), 0.19)
IRIS = material("Warm hazel brown iris", (0.12, 0.055, 0.025), 0.17, 0.02)
PUPIL = material("Pupil", (0.008, 0.014, 0.025), 0.18)
LIPS = material("Soft rose lips", (0.48, 0.16, 0.20), 0.48)
MOUTH_INNER = material("Natural mouth interior", (0.075, 0.018, 0.025), 0.88)
CLOTH = material("Matte graphite black jacket", (0.018, 0.027, 0.042), 0.78)
DARK = material("Jacket dark trim", (0.045, 0.065, 0.085), 0.62)
BLUE_TRIM = material("Electric blue illuminated trim", (0.015, 0.24, 0.72), 0.28, 0.18)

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
bone("Neck", (0, 0, 1.35), (0, 0, 1.62), "Root")
bone("Head", (0, 0, 1.58), (0, 0, 2.45), "Neck")
bone("Eye.L", (-0.25, -0.31, 1.88), (-0.25, -0.43, 1.88), "Head")
bone("Eye.R", (0.25, -0.31, 1.88), (0.25, -0.43, 1.88), "Head")
bone("Hair.Front.01", (0, -0.05, 2.36), (0, -0.16, 2.12), "Head")
bone("Hair.Front.02", (0, -0.16, 2.12), (0, -0.22, 1.91), "Hair.Front.01")
bone("Hair.Side.L.01", (-0.39, 0.0, 2.20), (-0.48, 0.0, 1.72), "Head")
bone("Hair.Side.R.01", (0.39, 0.0, 2.20), (0.48, 0.0, 1.72), "Head")
bpy.ops.object.mode_set(mode="OBJECT")
for b in arm_data.bones:
    b.use_deform = True

def skin_to(obj, bone_name):
    obj.parent = rig
    mod = obj.modifiers.new("Assistant Armature", "ARMATURE")
    mod.object = rig
    vg = obj.vertex_groups.new(name=bone_name)
    vg.add(list(range(len(obj.data.vertices))), 1.0, "REPLACE")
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
skin_to(torso, "Root")
neck = uv_sphere("Neck mesh", (0, 0, 1.48), (0.19, 0.19, 0.34), SKIN)
skin_to(neck, "Neck")
collar = uv_sphere("Uniform collar", (0, -0.015, 1.35), (0.31, 0.27, 0.12), DARK)
skin_to(collar, "Neck")

head = uv_sphere("Face_Morphs", (0, 0, 1.98), (0.47, 0.405, 0.60), SKIN, 96, 64)
for vertex in head.data.vertices:
    z_norm = vertex.co.z / 0.60
    if z_norm < -0.12:
        t = min(1.0, max(0.0, (-z_norm - 0.12) / 0.88))
        vertex.co.x *= 1.0 - 0.20 * t
    elif 0.05 < z_norm < 0.48:
        vertex.co.x *= 1.0 + 0.035 * (1.0 - abs(z_norm - 0.25) / 0.23)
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

blink_components = {"L": [], "R": []}
for side, x, eye_bone in (("L", -0.205, "Eye.L"), ("R", 0.205, "Eye.R")):
    eye = uv_sphere("EyeWhite." + side, (x, -0.355, 2.035), (0.105, 0.055, 0.067), EYE_WHITE)
    skin_to(eye, eye_bone)
    add_eye_blink_morphs(eye, side)
    blink_components[side].append(eye)
    iris = uv_sphere("BlueIris." + side, (x, -0.407, 2.035), (0.047, 0.022, 0.049), IRIS)
    skin_to(iris, eye_bone)
    add_eye_blink_morphs(iris, side)
    blink_components[side].append(iris)
    pupil = uv_sphere("Pupil." + side, (x, -0.426, 2.035), (0.021, 0.012, 0.029), PUPIL)
    skin_to(pupil, eye_bone)
    add_eye_blink_morphs(pupil, side)
    blink_components[side].append(pupil)
    catchlight = uv_sphere("EyeCatchlight." + side, (x-0.014, -0.440, 2.056), (0.010, 0.006, 0.012), EYE_WHITE, 20, 12)
    skin_to(catchlight, eye_bone)
    brow = capsule("Brow." + side, (x-0.09, -0.355, 2.16), (x+0.09, -0.355, 2.17), 0.018, HAIR)
    skin_to(brow, "Head")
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

nose_bridge = uv_sphere("NoseBridge_Morphs", (0, -0.382, 1.985), (0.038, 0.040, 0.105), SKIN)
skin_to(nose_bridge, "Head")
add_zone_morphs(nose_bridge, [
    ("noseBridgeCompress", 0.000, 0.004, -0.010),
    ("noseBridgeStretch", 0.000, -0.004, 0.010),
    ("noseBridgeNarrow", -0.008, 0.000, 0.000),
])
nose = uv_sphere("NoseTip_Morphs", (0, -0.435, 1.925), (0.060, 0.061, 0.052), SKIN)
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
mouth = uv_sphere("MouthInterior", (0, -0.386, 1.814), (0.104, 0.018, 0.047), MOUTH_INNER)
skin_to(mouth, "Head")
bpy.context.view_layer.objects.active = mouth
mouth.shape_key_add(name="Basis")
open_mouth = mouth.shape_key_add(name="jawOpen")
for index, vertex in enumerate(mouth.data.vertices):
    if vertex.co.z < 0:
        open_mouth.data[index].co.z -= 0.035
    else:
        open_mouth.data[index].co.z += 0.025
upper_lip = uv_sphere("UpperLip", (0, -0.405, 1.835), (0.115, 0.027, 0.026), LIPS)
skin_to(upper_lip, "Head")
lower_lip = uv_sphere("LowerLip", (0, -0.408, 1.795), (0.105, 0.026, 0.028), LIPS)

skin_to(lower_lip, "Head")

# Dedicated tongue mesh with independent oral articulation shape keys.
# The mesh is exported as its own skinned GLB primitive; downstream importers
# must bind these semantic names rather than relying on morph-target indices.
tongue = uv_sphere("Tongue_Morphs", (0.0, -0.430, 1.785), (0.061, 0.090, 0.024), LIPS, 48, 32)
skin_to(tongue, "Head")
tongue.shape_key_add(name="Basis")
tongue_controls = {
    "tongueOut": (0.0, -0.060, 0.000),
    "tongueUp": (0.0, 0.000, 0.026),
    "tongueDown": (0.0, 0.000, -0.020),
    "tongueCurl": (0.0, -0.010, 0.018),
}
for morph_name, delta in tongue_controls.items():
    key = tongue.shape_key_add(name=morph_name)
    for index, vertex in enumerate(tongue.data.vertices):
        x, y, z = vertex.co
        # Bias the deformation toward the tip (negative local Y).
        tip_weight = max(0.0, min(1.0, (-y / 0.090 + 0.15) / 0.85))
        key.data[index].co += Vector(delta) * tip_weight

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
skin_to(jaw, "Head")
add_zone_morphs(jaw, [
    ("jawOpen", 0.000, 0.012, -0.045),
    ("jawForward", 0.000, -0.025, 0.000),
    ("jawLeft", -0.025, 0.000, 0.000),
    ("jawRight", 0.025, 0.000, 0.000),
    ("jawClench", 0.000, 0.000, 0.012),
    ("jawShiftLeft", -0.014, 0.000, -0.004),
    ("jawShiftRight", 0.014, 0.000, -0.004),
])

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
    cheek = uv_sphere("Cheek_Morphs." + side, (sign*0.255, -0.330, 1.875), (0.082, 0.008, 0.060), SKIN, 40, 24)
    skin_to(cheek, "Head")
    add_zone_morphs(cheek, [
        ("cheekRaise" + side, 0.000, -0.006, 0.022),
        ("cheekSquint" + side, 0.000, -0.003, 0.014),
        ("cheekPuff" + side, sign*0.018, -0.014, 0.000),
        ("cheekSuck" + side, -sign*0.012, 0.012, -0.004),
    ])


for side, sign in (("L", -1), ("R", 1)):
    ear = uv_sphere("Ear." + side, (sign*0.445, -0.005, 1.98), (0.105, 0.105, 0.17), SKIN)
    skin_to(ear, "Head")
    inner_ear = uv_sphere("EarInner." + side, (sign*0.505, -0.083, 1.985), (0.043, 0.035, 0.095), LIPS)
    skin_to(inner_ear, "Head")

cap = uv_sphere("HairCap", (0, 0.055, 2.26), (0.49, 0.43, 0.42), HAIR)
skin_to(cap, "Head")
front = uv_sphere("FrontFringe", (0, -0.30, 2.22), (0.34, 0.16, 0.18), HAIR)
skin_to(front, "Hair.Front.01")
front2 = capsule("FrontLock02", (0, -0.33, 2.22), (0, -0.35, 2.04), 0.095, HAIR)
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
            0.018, EYE_WHITE, vertices=16
        )
        skin_to(strand, bn)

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

# Studio render and a short facial-expression loop for visual review.
scene = bpy.context.scene
scene.render.engine = "BLENDER_EEVEE_NEXT"
scene.render.resolution_x = 384
scene.render.resolution_y = 384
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
FRAME_COUNT = 24
scene.frame_start, scene.frame_end = 1, FRAME_COUNT
if not SKIP_PREVIEW:
    for frame in range(1, FRAME_COUNT + 1):
        scene.frame_set(frame)
        blink = 0.0
        if 11 <= frame <= 15:
            blink = (frame - 10) / 2.5 if frame <= 12 else (16 - frame) / 2.5
        head_keys["eyeBlinkLeft"].value = max(0.0, min(1.0, blink))
        head_keys["eyeBlinkRight"].value = max(0.0, min(1.0, blink))
        for side, morph_name in (("L", "eyeBlinkLeft"), ("R", "eyeBlinkRight")):
            for component in blink_components[side]:
                component.data.shape_keys.key_blocks[morph_name].value = max(0.0, min(1.0, blink))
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
        scene.render.filepath = str(preview_dir / f"frame_{frame:03d}.png")
        bpy.ops.render.render(write_still=True)

print(f"Rendered {FRAME_COUNT} avatar preview frames: {preview_dir}")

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
