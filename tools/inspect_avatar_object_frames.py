#!/usr/bin/env python3
"""Read-only inventory of MHR and legacy avatar object coordinate frames.

No mesh, armature, bind pose, vertex group, or source file is modified.
"""
from __future__ import annotations
import argparse
import json
import math
import sys
from pathlib import Path
import bpy
from mathutils import Vector


def vec(v):
    return [round(float(x), 7) for x in v]


def matrix_rows(m):
    return [[round(float(v), 7) for v in row] for row in m]


def object_bounds(obj):
    points = [obj.matrix_world @ Vector(corner) for corner in obj.bound_box]
    if not points:
        return None
    low = [min(p[i] for p in points) for i in range(3)]
    high = [max(p[i] for p in points) for i in range(3)]
    return {"min": vec(low), "max": vec(high),
            "size": vec([high[i] - low[i] for i in range(3)])}


def inventory(label):
    records = []
    for obj in sorted(bpy.context.scene.objects, key=lambda x: x.name):
        if obj.type not in {"ARMATURE", "MESH"}:
            continue
        row = {
            "name": obj.name, "type": obj.type,
            "parent": obj.parent.name if obj.parent else None,
            "location": vec(obj.location), "rotation_euler": vec(obj.rotation_euler),
            "scale": vec(obj.scale), "matrix_world": matrix_rows(obj.matrix_world),
            "bounds_world": object_bounds(obj) if obj.type == "MESH" else None,
        }
        if obj.type == "ARMATURE":
            bones = []
            for b in obj.data.bones:
                head = obj.matrix_world @ b.head_local
                tail = obj.matrix_world @ b.tail_local
                bones.append({
                    "name": b.name, "parent": b.parent.name if b.parent else None,
                    "head_world": vec(head), "tail_world": vec(tail),
                    "length_world": round((tail-head).length, 7),
                    "use_deform": bool(b.use_deform)
                })
            row["bone_count"] = len(bones)
            row["root_bones"] = [b["name"] for b in bones if b["parent"] is None]
            row["bones"] = bones
        else:
            row["vertex_count"] = len(obj.data.vertices)
            row["vertex_group_names"] = [g.name for g in obj.vertex_groups]
            # Record actual non-zero influence usage, not merely the existence of
            # vertex groups. Legacy anatomical proxies currently expose every
            # rig group, so group-name presence alone is not evidence of binding.
            usage = {
                group.index: {
                    "name": group.name,
                    "weighted_vertex_count": 0,
                    "total_weight": 0.0,
                    "max_weight": 0.0,
                }
                for group in obj.vertex_groups
            }
            unweighted_vertices = 0
            max_influences_per_vertex = 0
            for vertex in obj.data.vertices:
                active = 0
                for assignment in vertex.groups:
                    if assignment.weight <= 0.0 or assignment.group not in usage:
                        continue
                    record = usage[assignment.group]
                    record["weighted_vertex_count"] += 1
                    record["total_weight"] += float(assignment.weight)
                    record["max_weight"] = max(record["max_weight"], float(assignment.weight))
                    active += 1
                if active == 0:
                    unweighted_vertices += 1
                max_influences_per_vertex = max(max_influences_per_vertex, active)
            row["vertex_group_weight_usage"] = [
                {
                    "name": item["name"],
                    "weighted_vertex_count": item["weighted_vertex_count"],
                    "total_weight": round(item["total_weight"], 8),
                    "max_weight": round(item["max_weight"], 8),
                }
                for item in usage.values()
            ]
            row["unweighted_vertex_count"] = unweighted_vertices
            row["max_influences_per_vertex"] = max_influences_per_vertex
            row["armature_modifiers"] = [
                {"name": m.name, "target": m.object.name if m.object else None}
                for m in obj.modifiers if m.type == "ARMATURE"
            ]
        records.append(row)
    return {"label": label, "objects": records}


def main():
    argv = sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser()
    parser.add_argument("--mhr-fbx", type=Path, required=True)
    parser.add_argument("--target-glb", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args(argv)
    for p in (args.mhr_fbx, args.target_glb):
        if not p.is_file():
            raise FileNotFoundError(p)
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.fbx(filepath=str(args.mhr_fbx.resolve()), use_anim=False)
    mhr = inventory("official_meta_mhr_lod0_fbx")
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.gltf(filepath=str(args.target_glb.resolve()))
    target = inventory("legacy_avatar_glb_read_only")
    result = {
        "schema_version": 1, "status": "INSPECTED_READ_ONLY",
        "blender_version": bpy.app.version_string,
        "mhr": mhr, "legacy_avatar": target,
        "policy": "No transforms, mesh vertices, bind poses, or weights were changed."
    }
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(result, indent=2)+"\n", encoding="utf-8")
    print(json.dumps({"status": result["status"],
                      "mhr_armatures": sum(o["type"]=="ARMATURE" for o in mhr["objects"]),
                      "legacy_armatures": sum(o["type"]=="ARMATURE" for o in target["objects"]),
                      "mhr_meshes": sum(o["type"]=="MESH" for o in mhr["objects"]),
                      "legacy_meshes": sum(o["type"]=="MESH" for o in target["objects"])}))


if __name__ == "__main__":
    main()
