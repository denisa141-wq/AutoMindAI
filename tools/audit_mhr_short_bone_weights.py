"""Read-only MHR short-bone weight and disposable deformation audit.

The four flagged segments are inspected without editing source FBX data. A copied
armature/mesh pair is used for a small diagnostic rotation. This is not an
anatomical pose validation or a production deformation test.
"""
import argparse
import hashlib
import json
import math
import sys
from pathlib import Path

import bpy

TARGET_PAIRS = (("l_foot", "r_foot"), ("l_wrist_twist", "r_wrist_twist"))
ROTATION_DEGREES = 5.0


def source_snapshot(armature, mesh):
    digest = hashlib.sha256()
    for bone in sorted(armature.data.bones, key=lambda item: item.name):
        digest.update(bone.name.encode("utf-8"))
        digest.update((bone.parent.name if bone.parent else "").encode("utf-8"))
        digest.update(bytes((int(bone.use_connect), int(bone.use_deform))))
        values = [*bone.head_local, *bone.tail_local]
        values.extend(value for row in bone.matrix_local for value in row)
        for value in values:
            digest.update(f"{float(value):.9g},".encode("ascii"))
    for vertex in mesh.data.vertices:
        for value in vertex.co:
            digest.update(f"{float(value):.9g},".encode("ascii"))
        for assignment in sorted(vertex.groups, key=lambda item: item.group):
            digest.update(f"{assignment.group}:{assignment.weight:.9g};".encode("ascii"))
    for group in mesh.vertex_groups:
        digest.update(group.name.encode("utf-8"))
    return digest.hexdigest()


def group_metrics(mesh, group_name):
    group = mesh.vertex_groups.get(group_name)
    if group is None:
        return {"present": False, "influenced_vertices": 0, "total_weight": 0.0}
    weights = []
    for vertex in mesh.data.vertices:
        for assignment in vertex.groups:
            if assignment.group == group.index and assignment.weight > 0.0:
                weights.append(float(assignment.weight))
                break
    ordered = sorted(weights)
    percentile = lambda fraction: (
        round(ordered[min(len(ordered) - 1, round((len(ordered) - 1) * fraction))], 9)
        if ordered else None
    )
    return {
        "present": True,
        "influenced_vertices": len(weights),
        "total_vertices": len(mesh.data.vertices),
        "coverage_ratio": round(len(weights) / max(1, len(mesh.data.vertices)), 9),
        "total_weight": round(sum(weights), 9),
        "mean_weight": round(sum(weights) / len(weights), 9) if weights else None,
        "min_weight": round(min(weights), 9) if weights else None,
        "p50_weight": percentile(0.50),
        "p95_weight": percentile(0.95),
        "max_weight": round(max(weights), 9) if weights else None,
    }


def evaluated_world_positions(mesh):
    depsgraph = bpy.context.evaluated_depsgraph_get()
    evaluated = mesh.evaluated_get(depsgraph)
    evaluated_mesh = evaluated.to_mesh()
    try:
        return [evaluated.matrix_world @ vertex.co for vertex in evaluated_mesh.vertices]
    finally:
        evaluated.to_mesh_clear()


def disposable_rotation(armature, mesh, bone_name, baseline_positions):
    arm_copy = armature.copy()
    arm_copy.data = armature.data.copy()
    arm_copy.name = "AUDIT_ONLY_ARMATURE_" + bone_name
    bpy.context.scene.collection.objects.link(arm_copy)
    arm_copy.matrix_world = armature.matrix_world.copy()

    mesh_copy = mesh.copy()
    mesh_copy.data = mesh.data.copy()
    mesh_copy.name = "AUDIT_ONLY_MESH_" + bone_name
    bpy.context.scene.collection.objects.link(mesh_copy)
    mesh_copy.parent = arm_copy
    mesh_copy.matrix_world = mesh.matrix_world.copy()
    for modifier in mesh_copy.modifiers:
        if modifier.type == "ARMATURE":
            modifier.object = arm_copy

    arm_data_copy = arm_copy.data
    mesh_data_copy = mesh_copy.data
    try:
        pose_bone = arm_copy.pose.bones.get(bone_name)
        if pose_bone is None:
            raise RuntimeError(f"Disposable rig is missing pose bone {bone_name}")
        pose_bone.rotation_mode = "XYZ"
        pose_bone.rotation_euler.x = math.radians(ROTATION_DEGREES)
        bpy.context.view_layer.update()
        positions = evaluated_world_positions(mesh_copy)
        group = mesh.vertex_groups.get(bone_name)
        if group is None:
            return {
                "status": "NO_VERTEX_GROUP",
                "rotation_degrees_local_x": ROTATION_DEGREES,
                "influenced_vertices": 0,
                "max_displacement_world": 0.0,
                "mean_displacement_world": 0.0,
            }
        displacements = []
        for vertex in mesh.data.vertices:
            weight = 0.0
            for assignment in vertex.groups:
                if assignment.group == group.index:
                    weight = assignment.weight
                    break
            if weight <= 0.0:
                continue
            if vertex.index >= len(positions) or vertex.index >= len(baseline_positions):
                raise RuntimeError("Evaluated mesh vertex count changed during disposable test")
            displacements.append((positions[vertex.index] - baseline_positions[vertex.index]).length)
        return {
            "status": "PASS" if displacements else "NO_INFLUENCED_VERTICES",
            "rotation_degrees_local_x": ROTATION_DEGREES,
            "influenced_vertices": len(displacements),
            "max_displacement_world": round(max(displacements), 10) if displacements else 0.0,
            "mean_displacement_world": round(sum(displacements) / len(displacements), 10) if displacements else 0.0,
            "note": "Diagnostic local-X perturbation on copied objects only; not an anatomical pose."
        }
    finally:
        bpy.data.objects.remove(mesh_copy, do_unlink=True)
        bpy.data.objects.remove(arm_copy, do_unlink=True)
        bpy.data.meshes.remove(mesh_data_copy)
        bpy.data.armatures.remove(arm_data_copy)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser()
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args(argv)
    if not args.fbx.is_file():
        raise FileNotFoundError(args.fbx)
    args.out.parent.mkdir(parents=True, exist_ok=True)

    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.fbx(filepath=str(args.fbx.resolve()), use_anim=False)
    armatures = [obj for obj in bpy.context.scene.objects if obj.type == "ARMATURE"]
    if len(armatures) != 1:
        raise RuntimeError(f"Expected one armature, found {len(armatures)}")
    armature = armatures[0]
    meshes = [
        obj for obj in bpy.context.scene.objects if obj.type == "MESH"
        and any(mod.type == "ARMATURE" and mod.object == armature for mod in obj.modifiers)
    ]
    if len(meshes) != 1:
        raise RuntimeError(f"Expected one skinned source mesh, found {len(meshes)}")
    mesh = meshes[0]

    required_bones = {name for pair in TARGET_PAIRS for name in pair}
    actual_bones = {bone.name for bone in armature.data.bones}
    missing = sorted(required_bones - actual_bones)
    if len(actual_bones) != 126 or missing:
        raise RuntimeError(f"Canonical rig contract failed: bones={len(actual_bones)}, missing={missing}")

    before = source_snapshot(armature, mesh)
    baseline_positions = evaluated_world_positions(mesh)
    bone_report = {}
    for name in sorted(required_bones):
        bone = armature.data.bones[name]
        head_world = armature.matrix_world @ bone.head_local
        tail_world = armature.matrix_world @ bone.tail_local
        bone_report[name] = {
            "parent": bone.parent.name if bone.parent else None,
            "connected": bool(bone.use_connect),
            "deform": bool(bone.use_deform),
            "length_armature_local": round((bone.tail_local - bone.head_local).length, 10),
            "length_world": round((tail_world - head_world).length, 10),
            "vertex_group": group_metrics(mesh, name),
            "disposable_deformation": disposable_rotation(
                armature, mesh, name, baseline_positions
            ),
        }

    symmetry = {}
    for left, right in TARGET_PAIRS:
        lm, rm = bone_report[left]["vertex_group"], bone_report[right]["vertex_group"]
        count_delta = abs(lm["influenced_vertices"] - rm["influenced_vertices"])
        weight_delta = abs(lm["total_weight"] - rm["total_weight"])
        denominator = max(lm["total_weight"], rm["total_weight"], 1e-12)
        symmetry[f"{left}:{right}"] = {
            "influenced_vertex_count_delta": count_delta,
            "total_weight_absolute_delta": round(weight_delta, 9),
            "total_weight_relative_delta": round(weight_delta / denominator, 9),
            "aggregate_symmetry_status": (
                "PASS" if count_delta == 0 and weight_delta / denominator <= 0.05
                else "REVIEW"
            ),
            "note": "Aggregate comparison only; vertex-to-vertex mirror correspondence is not inferred."
        }

    after = source_snapshot(armature, mesh)
    if before != after:
        raise RuntimeError("Source FBX armature/mesh/weights changed during read-only audit")
    report = {
        "status": "PASS" if all(
            item["vertex_group"]["present"]
            and item["vertex_group"]["influenced_vertices"] > 0
            and item["disposable_deformation"]["status"] == "PASS"
            for item in bone_report.values()
        ) else "REVIEW_REQUIRED",
        "source": args.fbx.name,
        "bone_count": len(actual_bones),
        "mesh": mesh.name,
        "mesh_vertex_count": len(mesh.data.vertices),
        "targets": bone_report,
        "left_right_aggregate_comparison": symmetry,
        "source_snapshot_sha256_before": before,
        "source_snapshot_sha256_after": after,
        "source_unchanged": before == after,
        "safety": {
            "source_fbx_edited": False,
            "source_armature_edited": False,
            "source_mesh_edited": False,
            "source_skin_weights_edited": False,
            "deformation_test_uses_disposable_copies": True,
        },
        "limitations": [
            "The 5-degree local-X perturbation is diagnostic, not an anatomically authored motion.",
            "Aggregate left/right weight comparison does not prove vertex-wise mirror symmetry.",
            "PASS means measurable influence exists and the source remained unchanged; it does not certify anatomical correctness."
        ],
    }
    args.out.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report))
    # REVIEW_REQUIRED is a valid audit result: preserve the report and let reviewers
    # decide whether absent/unused helper groups are expected for this source rig.


if __name__ == "__main__":
    main()
