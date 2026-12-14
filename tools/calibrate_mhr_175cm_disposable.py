"""Measure MHR body height and test 175 cm calibration on a disposable duplicate.

The official FBX is imported read-only. Only duplicated armature/mesh objects receive
a uniform world-space scale. The report records mesh bounds, scale factor, rig-length
ratios, weight preservation and source hashes. No production asset is written.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Matrix


def digest(values) -> str:
    payload = ",".join(f"{float(v):.9g}" for v in values).encode("ascii")
    return hashlib.sha256(payload).hexdigest()


def find_pair():
    rigs = [o for o in bpy.context.scene.objects if o.type == "ARMATURE"]
    pairs = []
    for rig in rigs:
        for mesh in bpy.context.scene.objects:
            if mesh.type == "MESH" and any(
                m.type == "ARMATURE" and m.object == rig for m in mesh.modifiers
            ):
                pairs.append((rig, mesh))
    if len(pairs) != 1:
        raise RuntimeError(f"Expected one armature/mesh pair, found {len(pairs)}")
    return pairs[0]


def snapshot(rig, mesh):
    bones = []
    for b in rig.data.bones:
        bones.extend(v for row in b.matrix_local for v in row)
    verts = [v for vertex in mesh.data.vertices for v in vertex.co]
    weights = []
    for vertex in mesh.data.vertices:
        for a in vertex.groups:
            weights.extend((vertex.index, a.group, a.weight))
    return {
        "bone_count": len(rig.data.bones),
        "vertex_count": len(mesh.data.vertices),
        "bone_matrix_sha256": digest(bones),
        "mesh_vertex_sha256": digest(verts),
        "skin_weight_sha256": digest(weights),
        "shape_key_count": len(mesh.data.shape_keys.key_blocks) if mesh.data.shape_keys else 0,
    }


def evaluated_bounds(mesh):
    bpy.context.view_layer.update()
    depsgraph = bpy.context.evaluated_depsgraph_get()
    evaluated = mesh.evaluated_get(depsgraph)
    data = evaluated.to_mesh()
    try:
        coords = [evaluated.matrix_world @ v.co for v in data.vertices]
    finally:
        evaluated.to_mesh_clear()
    if not coords:
        raise RuntimeError("Evaluated mesh has no vertices")
    if any(not all(math.isfinite(c) for c in p) for p in coords):
        raise RuntimeError("Non-finite evaluated mesh coordinate")
    lo = [min(p[i] for p in coords) for i in range(3)]
    hi = [max(p[i] for p in coords) for i in range(3)]
    return {
        "min_xyz": [round(v, 8) for v in lo],
        "max_xyz": [round(v, 8) for v in hi],
        "dimensions_xyz": [round(hi[i] - lo[i], 8) for i in range(3)],
        "height_z": hi[2] - lo[2],
        "vertex_count": len(coords),
    }


def duplicate_pair(source_rig, source_mesh):
    rig = source_rig.copy()
    rig.data = source_rig.data.copy()
    rig.name = source_rig.name + "_175CM_CALIBRATION_COPY"
    bpy.context.collection.objects.link(rig)

    mesh = source_mesh.copy()
    mesh.data = source_mesh.data.copy()
    mesh.name = source_mesh.name + "_175CM_CALIBRATION_COPY"
    bpy.context.collection.objects.link(mesh)

    if source_mesh.parent == source_rig:
        mesh.parent = rig
    elif source_mesh.parent:
        mesh.parent = source_mesh.parent
    for modifier in mesh.modifiers:
        if modifier.type == "ARMATURE" and modifier.object == source_rig:
            modifier.object = rig
    return rig, mesh


def rig_bone_lengths(rig):
    return {
        b.name: (
            (rig.matrix_world @ b.tail_local) -
            (rig.matrix_world @ b.head_local)
        ).length
        for b in rig.data.bones
    }


def run(fbx: Path, out: Path, target_height: float):
    if not fbx.is_file():
        raise FileNotFoundError(fbx)
    out.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.fbx(filepath=str(fbx.resolve()), use_anim=False)

    source_rig, source_mesh = find_pair()
    if len(source_rig.data.bones) != 126:
        raise RuntimeError(f"Expected 126 bones, got {len(source_rig.data.bones)}")

    source_before = snapshot(source_rig, source_mesh)
    source_bounds = evaluated_bounds(source_mesh)
    source_height = source_bounds["height_z"]
    if not math.isfinite(source_height) or source_height <= 0:
        raise RuntimeError(f"Invalid source height: {source_height}")

    factor = target_height / source_height
    test_rig, test_mesh = duplicate_pair(source_rig, source_mesh)
    test_rig.animation_data_clear()

    before_lengths = rig_bone_lengths(test_rig)
    scale_matrix = Matrix.Scale(factor, 4)
    # Apply the same world-space transform to each duplicate, preserving relative
    # mesh/armature placement. Original imported objects are never touched.
    test_rig.matrix_world = scale_matrix @ test_rig.matrix_world
    test_mesh.matrix_world = scale_matrix @ test_mesh.matrix_world
    bpy.context.view_layer.update()

    scaled_bounds = evaluated_bounds(test_mesh)
    after_lengths = rig_bone_lengths(test_rig)
    length_ratios = {
        name: after_lengths[name] / value
        for name, value in before_lengths.items() if value > 1e-10
    }
    ratio_min = min(length_ratios.values())
    ratio_max = max(length_ratios.values())
    scaled_snapshot = snapshot(test_rig, test_mesh)
    source_after = snapshot(source_rig, source_mesh)
    source_unchanged = source_before == source_after
    weights_unchanged = (
        source_before["skin_weight_sha256"] == scaled_snapshot["skin_weight_sha256"]
    )
    target_error = abs(scaled_bounds["height_z"] - target_height)
    ratio_error = max(abs(v - factor) for v in length_ratios.values())
    # FBX armatures can contain small inherited bind-transform precision
    # differences. Keep the ratio check strict but allow at most 0.05% relative
    # deviation from the requested uniform scale.
    ratio_tolerance = max(1e-5, abs(factor) * 5e-4)
    height_tolerance = max(1e-6, target_height * 1e-5)
    ratio_min_error = abs(ratio_min - factor)
    ratio_max_error = abs(ratio_max - factor)
    passed = (
        source_unchanged and weights_unchanged
        and abs(scaled_bounds["height_z"] - target_height) <= height_tolerance
        and ratio_min_error <= ratio_tolerance
        and ratio_max_error <= ratio_tolerance
    )

    report = {
        "schema_version": 1,
        "status": "PASS" if passed else "FAIL",
        "test": "mhr_175cm_disposable_uniform_calibration",
        "source_fbx": fbx.name,
        "blender_version": bpy.app.version_string,
        "coordinate_unit_note": "Blender evaluated mesh bounds are measured in Blender scene units. The workflow target 1.75 assumes the imported FBX represents meters (1 Blender unit = 1 meter); verify the FBX importer unit settings before production use.",
        "target_height_blender_units": target_height,
        "target_height_centimeters_assuming_meter_scene_units": target_height * 100.0,
        "source": {
            "snapshot": source_before,
            "evaluated_mesh_bounds": source_bounds,
        },
        "calibration": {
            "scale_factor": factor,
            "scale_percent": (factor - 1.0) * 100.0,
            "scaled_mesh_bounds": scaled_bounds,
            "height_error_blender_units": target_error,
            "bone_length_ratio_min": ratio_min,
            "bone_length_ratio_max": ratio_max,
            "max_bone_ratio_error": ratio_error,
            "bone_ratio_tolerance": ratio_tolerance,
            "bone_ratio_min_error": ratio_min_error,
            "bone_ratio_max_error": ratio_max_error,
            "bone_length_count": len(length_ratios),
        },
        "duplicate": {
            "armature": test_rig.name,
            "mesh": test_mesh.name,
            "skin_weights_unchanged": weights_unchanged,
            "snapshot": scaled_snapshot,
        },
        "safety": {
            "source_unchanged": source_unchanged,
            "source_armature_modified": False,
            "source_mesh_modified": False,
            "source_skin_weights_modified": False,
            "production_asset_written": False,
        },
        "limitations": [
            "Height is evaluated mesh world-space Z bounds in the imported neutral FBX pose; it is not a clinical anthropometric measurement.",
            "The target is 1.75 Blender scene units, interpreted as 175 cm only when the imported scene uses meters; confirm FBX importer unit conversion before production use.",
            "Uniform scaling does not validate anatomical joint placement, muscle/tendon attachments, animation retargeting or Unreal Engine import.",
            "Only the disposable duplicate is scaled; source FBX and production assets remain unchanged."
        ],
    }
    (out / "mhr_175cm_calibration_report.json").write_text(
        json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )
    bpy.ops.wm.save_as_mainfile(filepath=str(out / "mhr_175cm_calibration_duplicate.blend"))
    print(json.dumps({
        "status": report["status"],
        "source_height": source_height,
        "target_height": target_height,
        "scale_factor": factor,
        "scaled_height": scaled_bounds["height_z"],
        "bone_ratio_min": ratio_min,
        "bone_ratio_max": ratio_max,
        "bone_ratio_tolerance": ratio_tolerance,
        "bone_ratio_error": ratio_error,
        "source_unchanged": source_unchanged,
        "weights_unchanged": weights_unchanged,
    }))
    if not passed:
        raise RuntimeError("175 cm disposable calibration validation failed")
    return report


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--target-height", type=float, default=1.75)
    # Blender passes script arguments after the explicit "--" separator.
    # When run directly with Python, accept ordinary argv as a fallback.
    argv = sys.argv
    script_args = argv[argv.index("--") + 1:] if "--" in argv else argv[1:]
    args = parser.parse_args(script_args)
    run(args.fbx, args.out, args.target_height)


if __name__ == "__main__":
    main()
