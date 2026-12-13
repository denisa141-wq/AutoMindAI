#!/usr/bin/env python3
"""Measure native MHR mesh drift under the imported armature in REST position.

Run inside Blender:
  blender --background --python-exit-code 1 --python tools/audit_mhr_bind_pose.py -- --fbx lod0.fbx --out bind_pose.json
The audit is read-only with respect to source FBX and does not transfer weights.
"""
from __future__ import annotations
import argparse
import json
import math
import sys
from pathlib import Path
import bpy
from mathutils import Vector

def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser()
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--max-rest-drift", type=float, default=1e-5)
    args = parser.parse_args(argv)
    if not args.fbx.is_file():
        raise FileNotFoundError(args.fbx)

    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.fbx(filepath=str(args.fbx.resolve()), use_anim=False)
    arms = [o for o in bpy.context.scene.objects if o.type == "ARMATURE"]
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    errors = []
    if len(arms) != 1:
        errors.append(f"expected exactly one armature, found {len(arms)}")
    if not meshes:
        errors.append("no mesh objects imported")
    rig = arms[0] if len(arms) == 1 else None
    if rig:
        if len(rig.data.bones) != 126:
            errors.append(f"expected 126 bones, found {len(rig.data.bones)}")
        rig.data.pose_position = "REST"

    mesh_reports = []
    scene = bpy.context.scene
    depsgraph = bpy.context.evaluated_depsgraph_get()
    for mesh in meshes:
        arm_mods = [m for m in mesh.modifiers if m.type == "ARMATURE"]
        valid_mods = [m for m in arm_mods if rig and m.object == rig]
        if not valid_mods:
            errors.append(f"{mesh.name}: no Armature modifier targeting imported MHR rig")
            continue
        if not mesh.vertex_groups:
            errors.append(f"{mesh.name}: no vertex groups")
        group_ids = {g.index for g in mesh.vertex_groups if rig and g.name in rig.data.bones}
        weighted = 0
        unweighted = 0
        max_influences = 0
        max_weight_sum_delta = 0.0
        for vertex in mesh.data.vertices:
            weights = [a.weight for a in vertex.groups if a.group in group_ids and a.weight > 0.0]
            if weights:
                weighted += 1
                max_influences = max(max_influences, len(weights))
                max_weight_sum_delta = max(max_weight_sum_delta, abs(sum(weights) - 1.0))
            else:
                unweighted += 1

        # Temporarily mute non-armature modifiers so this isolates the bind/rest
        # transform rather than subdivision, corrective shapes, or geometry nodes.
        muted = []
        for modifier in mesh.modifiers:
            if modifier.type != "ARMATURE" and modifier.show_viewport:
                modifier.show_viewport = False
                muted.append(modifier)
        try:
            depsgraph.update()
            evaluated = mesh.evaluated_get(depsgraph)
            evaluated_mesh = evaluated.to_mesh()
            if len(evaluated_mesh.vertices) != len(mesh.data.vertices):
                errors.append(f"{mesh.name}: evaluated vertex count changed in rest pose")
                drift_max = float("inf")
                drift_mean = float("inf")
            else:
                source_matrix = mesh.matrix_world
                evaluated_matrix = evaluated.matrix_world
                distances = [
                    ((source_matrix @ source_vertex.co) -
                     (evaluated_matrix @ evaluated_vertex.co)).length
                    for source_vertex, evaluated_vertex in zip(mesh.data.vertices, evaluated_mesh.vertices)
                ]
                drift_max = max(distances, default=0.0)
                drift_mean = sum(distances) / len(distances) if distances else 0.0
            evaluated.to_mesh_clear()
        finally:
            for modifier in muted:
                modifier.show_viewport = True
            depsgraph.update()

        row = {
            "mesh": mesh.name,
            "vertex_count": len(mesh.data.vertices),
            "weighted_vertex_count": weighted,
            "unweighted_vertex_count": unweighted,
            "max_influences_per_vertex": max_influences,
            "max_vertex_weight_sum_deviation": round(max_weight_sum_delta, 9),
            "rest_pose_max_vertex_drift": round(drift_max, 9) if math.isfinite(drift_max) else None,
            "rest_pose_mean_vertex_drift": round(drift_mean, 9) if math.isfinite(drift_mean) else None,
            "armature_modifier_targets": [m.object.name if m.object else None for m in valid_mods],
        }
        mesh_reports.append(row)
        if weighted == 0:
            errors.append(f"{mesh.name}: no vertices have non-zero MHR weights")
        if unweighted:
            errors.append(f"{mesh.name}: {unweighted} vertices have no non-zero MHR weights")
        if max_weight_sum_delta > 1e-4:
            errors.append(f"{mesh.name}: vertex weights are not normalized (max deviation {max_weight_sum_delta})")
        if not math.isfinite(drift_max) or drift_max > args.max_rest_drift:
            errors.append(f"{mesh.name}: rest-pose vertex drift {drift_max} exceeds {args.max_rest_drift}")

    result = {
        "schema_version": 1,
        "status": "FAIL" if errors else "PASS",
        "audit": "native_mhr_bind_pose_rest_deformation",
        "source_fbx": args.fbx.name,
        "armature": rig.name if rig else None,
        "bone_count": len(rig.data.bones) if rig else 0,
        "mesh_count": len(meshes),
        "max_allowed_rest_drift": args.max_rest_drift,
        "meshes": mesh_reports,
        "errors": errors,
        "source_modified": False,
        "skin_weights_transferred": False,
        "limitations": [
            "Measures evaluated Armature modifier output in REST position against source mesh world-space vertices.",
            "Does not yet certify animation retargeting or inverse-bind equivalence in Unreal Engine.",
            "No source FBX, mesh vertices, bind pose, or skin weights are modified."
        ]
    }
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"status": result["status"], "bone_count": result["bone_count"],
                      "mesh_count": result["mesh_count"], "errors": errors}))
    if errors:
        raise SystemExit(2)

if __name__ == "__main__":
    main()
