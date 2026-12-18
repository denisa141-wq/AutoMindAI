"""Run the real attachment tool inside Blender against a synthetic 126-bone rig.

This verifies Blender's actual bone-parenting behavior and jaw-follow response
without shipping or modifying the owner's production meshes.
"""
import hashlib
import pathlib
import runpy
import struct
import sys
import tempfile

import bpy
from mathutils import Matrix

ROOT = pathlib.Path(__file__).resolve().parents[2]
TOOL = ROOT / "tools" / "attach_user_skull_stl_mhr126.py"


def write_triangle_stl(path, offset):
    # One valid binary STL triangle, deliberately distinct per source.
    header = b"AutoMindAI CI synthetic STL".ljust(80, b" ")
    vertices = ((offset, 0.0, 0.0), (offset + 1.0, 0.0, 0.0), (offset, 1.0, 0.0))
    with path.open("wb") as stream:
        stream.write(header)
        stream.write(struct.pack("<I", 1))
        stream.write(struct.pack("<12fH", 0.0, 0.0, 1.0,
                                 *vertices[0], *vertices[1], *vertices[2], 0))


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def matrix_delta(a, b):
    return max(abs(float(a[r][c] - b[r][c])) for r in range(4) for c in range(4))


def build_fixture():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    arm_data = bpy.data.armatures.new("MHR126_CI_Armature")
    rig = bpy.data.objects.new("MHR126_CI", arm_data)
    bpy.context.scene.collection.objects.link(rig)
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    head = arm_data.edit_bones.new("c_head")
    head.head, head.tail = (0, 0, 1), (0, 0, 1.2)
    jaw = arm_data.edit_bones.new("c_jaw")
    jaw.head, jaw.tail, jaw.parent = (0, 0, 1), (0, 0, 0.8), head
    for i in range(124):
        bone = arm_data.edit_bones.new("ci_bone_%03d" % i)
        bone.head, bone.tail = (i * 0.001, 0, 0), (i * 0.001, 0, 0.01)
    bpy.ops.object.mode_set(mode="OBJECT")
    assert len(arm_data.bones) == 126

    mesh = bpy.data.meshes.new("ExistingBodyMesh")
    mesh.from_pydata([(0, 0, 0), (1, 0, 0), (0, 1, 0)], [], [(0, 1, 2)])
    body = bpy.data.objects.new("ExistingBody", mesh)
    bpy.context.scene.collection.objects.link(body)
    group = body.vertex_groups.new(name="body_existing_weight")
    group.add([0, 1, 2], 1.0, "REPLACE")
    return rig, body


def main():
    with tempfile.TemporaryDirectory(prefix="automindai-skull-ci-") as temp:
        temp = pathlib.Path(temp)
        cranium_path, jaw_path = temp / "cranium.stl", temp / "mandible.stl"
        write_triangle_stl(cranium_path, 10.0)
        write_triangle_stl(jaw_path, 20.0)
        rig, body = build_fixture()
        original_bones = [(b.name, b.parent.name if b.parent else None,
                           tuple(tuple(float(v) for v in row) for row in b.matrix_local))
                          for b in sorted(rig.data.bones, key=lambda x: x.name)]
        original_body_weights = [[(g.group, float(g.weight)) for g in v.groups]
                                 for v in body.data.vertices]
        # Blender STL import creates an identity object transform; vertex coordinates stay in mesh data.\n        cranium_before = Matrix.Identity(4)\n        mandible_before = Matrix.Identity(4)
        sys.argv = [
            "blender", "--", "--cranium-stl", str(cranium_path),
            "--mandible-stl", str(jaw_path),
            "--output-blend", str(temp / "attached.blend"),
            "--report", str(temp / "report.json"),
            "--expected-cranium-sha256", digest(cranium_path),
            "--expected-mandible-sha256", digest(jaw_path),
        ]
        try:\n            runpy.run_path(str(TOOL), run_name="__main__")\n        except SystemExit as exc:\n            assert exc.code == 0, "attachment tool exited with %r" % (exc.code,)

        cranium = bpy.data.objects["USER_STL_Cranium_Maxilla"]
        mandible = bpy.data.objects["USER_STL_Mandible"]
        assert cranium.parent == rig and cranium.parent_type == "BONE"
        assert cranium.parent_bone == "c_head"
        assert mandible.parent == rig and mandible.parent_type == "BONE"
        assert mandible.parent_bone == "c_jaw"
        assert cranium.data != mandible.data
        bpy.context.view_layer.update()
        assert matrix_delta(cranium.matrix_world, cranium_before) < 1e-6
        assert matrix_delta(mandible.matrix_world, mandible_before) < 1e-6

        # A pose rotation on c_jaw must move only the mandible attachment.
        cranium_world = cranium.matrix_world.copy()
        mandible_world = mandible.matrix_world.copy()
        rig.pose.bones["c_jaw"].rotation_mode = "XYZ"
        rig.pose.bones["c_jaw"].rotation_euler[0] = 0.35
        bpy.context.view_layer.update()
        assert matrix_delta(mandible.matrix_world, mandible_world) > 1e-4
        assert matrix_delta(cranium.matrix_world, cranium_world) < 1e-6

        current_bones = [(b.name, b.parent.name if b.parent else None,
                          tuple(tuple(float(v) for v in row) for row in b.matrix_local))
                         for b in sorted(rig.data.bones, key=lambda x: x.name)]
        current_body_weights = [[(g.group, float(g.weight)) for g in v.groups]
                                for v in body.data.vertices]
        assert original_bones == current_bones
        assert original_body_weights == current_body_weights
        print("BLENDER_INTEGRATION_PASS: 126 bones, transform preservation, c_jaw follows mandible, body weights unchanged")


if __name__ == "__main__":
    main()
