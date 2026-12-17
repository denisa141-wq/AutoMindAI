"""Run non-destructive deformation probes on a disposable duplicate of the MHR rig.

The source FBX is imported once, snapshotted, and never edited. All pose probes
are applied only to duplicated armature/mesh objects. This validates native
MHR skin deformation; it does NOT authorize legacy weight transfer or retargeting.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path

import bpy
from mathutils import Euler


def digest_numbers(values) -> str:
    payload = ",".join(f"{float(value):.9g}" for value in values).encode("ascii")
    return hashlib.sha256(payload).hexdigest()


def source_snapshot(armature, mesh):
    bone_data = []
    for bone in armature.data.bones:
        bone_data.extend(component for row in bone.matrix_local for component in row)
    vertex_data = []
    for vertex in mesh.data.vertices:
        vertex_data.extend(vertex.co)
    weight_data = []
    for vertex in mesh.data.vertices:
        for assignment in vertex.groups:
            weight_data.extend((vertex.index, assignment.group, assignment.weight))
    return {
        "bone_count": len(armature.data.bones),
        "vertex_count": len(mesh.data.vertices),
        "bone_matrix_sha256": digest_numbers(bone_data),
        "vertex_sha256": digest_numbers(vertex_data),
        "weight_sha256": digest_numbers(weight_data),
    }


def find_source_pair():
    armatures = [obj for obj in bpy.context.scene.objects if obj.type == "ARMATURE"]
    candidates = []
    for armature in armatures:
        for mesh in bpy.context.scene.objects:
            if mesh.type != "MESH":
                continue
            if any(mod.type == "ARMATURE" and mod.object == armature for mod in mesh.modifiers):
                candidates.append((armature, mesh))
    if len(candidates) != 1:
        raise RuntimeError(f"Expected exactly one armature/mesh pair, found {len(candidates)}")
    return candidates[0]


def duplicate_pair(source_armature, source_mesh):
    armature = source_armature.copy()
    armature.data = source_armature.data.copy()
    armature.name = source_armature.name + "_CALIBRATION_COPY"
    bpy.context.collection.objects.link(armature)

    mesh = source_mesh.copy()
    mesh.data = source_mesh.data.copy()
    mesh.name = source_mesh.name + "_CALIBRATION_COPY"
    bpy.context.collection.objects.link(mesh)
    mesh.parent = armature if source_mesh.parent == source_armature else source_mesh.parent
    for modifier in mesh.modifiers:
        if modifier.type == "ARMATURE" and modifier.object == source_armature:
            modifier.object = armature
    return armature, mesh


def evaluated_positions(mesh):
    depsgraph = bpy.context.evaluated_depsgraph_get()
    evaluated = mesh.evaluated_get(depsgraph)
    evaluated_mesh = evaluated.to_mesh()
    try:
        coords = [tuple(float(component) for component in vertex.co) for vertex in evaluated_mesh.vertices]
    finally:
        evaluated.to_mesh_clear()
    if not coords:
        raise RuntimeError("Evaluated mesh has no vertices")
    if any(not math.isfinite(component) for point in coords for component in point):
        raise RuntimeError("Evaluated mesh contains non-finite vertex coordinates")
    return coords


def probe_pose(armature, mesh, bone_names, axis, degrees):
    before = evaluated_positions(mesh)
    found = []
    for name in bone_names:
        bone = armature.pose.bones.get(name)
        if bone is None:
            continue
        bone.rotation_mode = "XYZ"
        rotation = [0.0, 0.0, 0.0]
        rotation[axis] = math.radians(degrees)
        bone.rotation_euler = Euler(rotation, "XYZ")
        found.append(name)
    if not found:
        return {"status": "FAIL_MISSING_BONE", "requested_bones": bone_names}
    bpy.context.view_layer.update()
    after = evaluated_positions(mesh)
    changed = sum(
        1 for left, right in zip(before, after)
        if sum((left[i] - right[i]) ** 2 for i in range(3)) > 1e-14
    )
    if len(before) != len(after):
        raise RuntimeError("Evaluated vertex count changed during pose probe")
    return {
        "status": "PASS" if changed > 0 else "FAIL_NO_DEFORMATION",
        "bones": found,
        "degrees": degrees,
        "changed_vertex_count": changed,
        "vertex_count": len(before),
        "changed_vertex_ratio": round(changed / len(before), 8),
    }


def probe_jaw_rotation_axes(source_armature, source_mesh, degrees=8.0):
    """Measure c_jaw response independently around each local axis on fresh copies.

    This is an axis-discovery probe, not an assertion that any candidate is the
    production jaw-open axis. Visual direction and collision review remain required.
    """
    group = source_mesh.vertex_groups.get("c_jaw")
    if group is None:
        raise RuntimeError("Native MHR mesh has no c_jaw vertex group")
    jaw_weights = []
    for vertex in source_mesh.data.vertices:
        weight = 0.0
        for assignment in vertex.groups:
            if assignment.group == group.index:
                weight = assignment.weight
                break
        if weight > 0.0:
            jaw_weights.append(weight)
    if not jaw_weights:
        raise RuntimeError("Native MHR c_jaw group has no weighted vertices")

    candidates = {}
    for axis in range(3):
        armature, mesh = duplicate_pair(source_armature, source_mesh)
        armature.animation_data_clear()
        bone = armature.pose.bones.get("c_jaw")
        if bone is None:
            raise RuntimeError("Disposable MHR rig is missing c_jaw")
        before = evaluated_positions(mesh)
        bone.rotation_mode = "XYZ"
        rotation = [0.0, 0.0, 0.0]
        rotation[axis] = math.radians(degrees)
        bone.rotation_euler = Euler(rotation, "XYZ")
        bpy.context.view_layer.update()
        after = evaluated_positions(mesh)
        if len(before) != len(after):
            raise RuntimeError("Jaw axis probe changed evaluated vertex count")
        displacements = [
            math.sqrt(sum((before[i][component] - after[i][component]) ** 2 for component in range(3)))
            for i in range(len(before))
        ]
        changed = [distance for distance in displacements if distance > 1e-7]
        candidates[("x", "y", "z")[axis]] = {
            "degrees": degrees,
            "changed_vertex_count": len(changed),
            "max_displacement": round(max(displacements, default=0.0), 9),
            "mean_changed_displacement": round(sum(changed) / len(changed), 9) if changed else 0.0,
            "status": "DEFORMS" if changed else "NO_DEFORMATION",
        }
        armature_data = armature.data
        bpy.data.objects.remove(mesh, do_unlink=True)
        bpy.data.objects.remove(armature, do_unlink=True)
        if armature_data.users == 0:
            bpy.data.armatures.remove(armature_data)
    return {
        "bone": "c_jaw",
        "weighted_vertex_count": len(jaw_weights),
        "weight_gt_005_vertex_count": sum(weight > 0.05 for weight in jaw_weights),
        "max_weight": max(jaw_weights),
        "axis_candidates": candidates,
        "status": "PASS" if any(item["status"] == "DEFORMS" for item in candidates.values()) else "FAIL_NO_JAW_DEFORMATION",
        "interpretation": "Axis candidates are measured only; production jaw-open axis requires visual anatomical review.",
    }


def run(fbx_path: Path, output_dir: Path):
    if not fbx_path.is_file():
        raise FileNotFoundError(fbx_path)
    output_dir.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.fbx(filepath=str(fbx_path.resolve()), use_anim=False)
    source_armature, source_mesh = find_source_pair()
    source_before = source_snapshot(source_armature, source_mesh)
    if source_before["bone_count"] != 126:
        raise RuntimeError(f"Expected 126 MHR bones, got {source_before['bone_count']}")

    test_armature, test_mesh = duplicate_pair(source_armature, source_mesh)
    test_armature.animation_data_clear()
    probes = {
        "neck_flexion": probe_pose(test_armature, test_mesh, ["c_neck"], 0, 12.0),
        "head_rotation": probe_pose(test_armature, test_mesh, ["c_head"], 2, 10.0),
        "left_elbow": probe_pose(test_armature, test_mesh, ["l_lowarm"], 0, 25.0),
        "right_elbow": probe_pose(test_armature, test_mesh, ["r_lowarm"], 0, 25.0),
        "left_knee": probe_pose(test_armature, test_mesh, ["l_lowleg"], 0, 20.0),
        "right_knee": probe_pose(test_armature, test_mesh, ["r_lowleg"], 0, 20.0),
    }
    jaw_probe = probe_jaw_rotation_axes(source_armature, source_mesh)
    source_after = source_snapshot(source_armature, source_mesh)
    unchanged = source_before == source_after
    report = {
        "schema_version": 1,
        "status": "PASS" if unchanged and all(item["status"] == "PASS" for item in probes.values()) and jaw_probe["status"] == "PASS" else "FAIL",
        "test_type": "native_mhr_disposable_duplicate_deformation_probe",
        "source_rig": source_before,
        "source_unchanged": unchanged,
        "duplicate_rig": {
            "armature": test_armature.name,
            "mesh": test_mesh.name,
            "skin_weights_copied_without_modification": True,
        },
        "probes": probes,
        "jaw_rotation_axis_probe": jaw_probe,
        "safety": {
            "source_armature_modified": False,
            "source_mesh_modified": False,
            "source_skin_weights_modified": False,
            "legacy_weights_transferred": False,
            "production_retarget_authorized": False,
        },
        "limitations": [
            "This validates native MHR deformation only on a disposable duplicate.",
            "It does not compare against the missing original legacy anatomical mesh.",
            "It does not authorize legacy skin-weight transfer or production retargeting.",
            "Visual muscle, tendon, corrective-shape and Unreal Engine validation remain separate.",
        ],
    }
    report_path = output_dir / "mhr_disposable_deformation_report.json"
    report_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    bpy.ops.wm.save_as_mainfile(filepath=str(output_dir / "mhr_disposable_deformation_probe.blend"))
    print(json.dumps({"status": report["status"], "source_unchanged": unchanged, "probes": probes, "jaw_rotation_axis_probe": jaw_probe}))
    if report["status"] != "PASS":
        raise RuntimeError("Disposable MHR deformation probe failed")
    return report


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    run(args.fbx, args.out)


if __name__ == "__main__":
    argv = __import__("sys").argv
    argv = argv[argv.index("--") + 1:] if "--" in argv else argv[1:]
    parsed = argparse.ArgumentParser()
    parsed.add_argument("--fbx", type=Path, required=True)
    parsed.add_argument("--out", type=Path, required=True)
    options = parsed.parse_args(argv)
    run(options.fbx, options.out)
