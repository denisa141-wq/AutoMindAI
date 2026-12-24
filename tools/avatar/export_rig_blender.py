"""Export one armature and one mesh to JSON for validate_rig.py.

This exporter is intentionally narrow. It does not modify the FBX, armature, bind pose or weights.
"""
import json
import sys

import bpy

source, target = sys.argv[sys.argv.index("--") + 1:][:2]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=source)
rigs = [o for o in bpy.context.scene.objects if o.type == "ARMATURE"]
meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
if len(rigs) != 1 or len(meshes) != 1:
    raise SystemExit(f"expected one armature and one mesh, got {len(rigs)} and {len(meshes)}")
bones = [{"name": b.name, "parent": b.parent.name if b.parent else None} for b in rigs[0].data.bones]
groups = {g.index: g.name for g in meshes[0].vertex_groups}
weights = [[[groups[g.group], g.weight] for g in v.groups if g.weight > 0] for v in meshes[0].data.vertices]
with open(target, "w", encoding="utf-8") as output:
    json.dump({"bones": bones, "weights": weights}, output)
