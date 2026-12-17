#!/usr/bin/env python3
"""Read-only source FBX vs exported GLB geometry/skin correspondence audit.

Run inside Blender 4.2:
  blender --background --python-exit-code 1 --python tools/audit_mhr_fbx_glb_correspondence.py -- \
    --fbx path/to/lod0.fbx --glb path/to/automindai_mhr_primary_126.glb --report out.json
"""
import argparse
import itertools
import json
import math
import statistics
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector
from mathutils.kdtree import KDTree

EXPECTED_BONES = 126
POSITION_TOLERANCE_SCALE = 1e-4
WEIGHT_TOLERANCE = 1e-4


def clear_scene():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)


def find_skinned_mesh():
    meshes = [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]
    skinned = [
        obj for obj in meshes
        if any(mod.type == "ARMATURE" and mod.object for mod in obj.modifiers)
    ]
    if len(skinned) != 1:
        raise RuntimeError(f"Expected exactly one skinned body mesh, found {len(skinned)}")
    mesh = skinned[0]
    armature = next(mod.object for mod in mesh.modifiers if mod.type == "ARMATURE" and mod.object)
    if len(armature.data.bones) != EXPECTED_BONES:
        raise RuntimeError(
            f"Expected {EXPECTED_BONES} bones on {armature.name}, found {len(armature.data.bones)}"
        )
    return mesh, armature


def capture_mesh(mesh, armature):
    bpy.context.view_layer.update()
    positions = [mesh.matrix_world @ vertex.co for vertex in mesh.data.vertices]
    group_names = {group.index: group.name for group in mesh.vertex_groups}
    weight_maps = []
    max_influences = 0
    for vertex in mesh.data.vertices:
        weights = {}
        for assignment in vertex.groups:
            name = group_names.get(assignment.group)
            weight = float(assignment.weight)
            if name and math.isfinite(weight) and weight > 1e-8:
                weights[name] = weights.get(name, 0.0) + weight
        weight_maps.append(weights)
        max_influences = max(max_influences, len(weights))
    return {
        "positions": positions,
        "weights": weight_maps,
        "bone_names": sorted(bone.name for bone in armature.data.bones),
        "mesh_name": mesh.name,
        "armature_name": armature.name,
        "max_influences": max_influences,
        "vertex_count": len(mesh.data.vertices),
    }


def bounds(points):
    minimum = Vector((
        min(point.x for point in points),
        min(point.y for point in points),
        min(point.z for point in points),
    ))
    maximum = Vector((
        max(point.x for point in points),
        max(point.y for point in points),
        max(point.z for point in points),
    ))
    return minimum, maximum, maximum - minimum


def axis_rotations():
    for permutation in itertools.permutations(range(3)):
        for signs in itertools.product((-1.0, 1.0), repeat=3):
            rows = []
            for output_axis in range(3):
                row = [0.0, 0.0, 0.0]
                row[permutation[output_axis]] = signs[output_axis]
                rows.append(row)
            rotation = Matrix(rows)
            if rotation.determinant() > 0.5:
                yield rotation


def find_similarity_transform(source_points, glb_points, source_tree):
    source_min, source_max, source_extent = bounds(source_points)
    glb_min, glb_max, glb_extent = bounds(glb_points)
    source_center = (source_min + source_max) * 0.5
    glb_center = (glb_min + glb_max) * 0.5
    diagonal = max(source_extent.length, 1.0)
    stride = max(1, len(glb_points) // 700)
    sample = glb_points[::stride]
    best = None

    for rotation in axis_rotations():
        rotated_extent = Vector([
            sum(abs(rotation[axis][component]) * glb_extent[component] for component in range(3))
            for axis in range(3)
        ])
        ratios = [
            source_extent[axis] / rotated_extent[axis]
            for axis in range(3)
            if rotated_extent[axis] > 1e-9 and source_extent[axis] > 1e-9
        ]
        if len(ratios) != 3:
            continue
        scale = statistics.median(ratios)
        extent_error = max(abs(ratio / scale - 1.0) for ratio in ratios)
        translation = source_center - scale * (rotation @ glb_center)
        distances = []
        for point in sample:
            transformed = scale * (rotation @ point) + translation
            _, _, distance = source_tree.find(transformed)
            distances.append(distance)
        score = statistics.median(distances) + extent_error * diagonal
        candidate = (score, scale, rotation, translation, extent_error)
        if best is None or candidate[0] < best[0]:
            best = candidate

    if best is None:
        raise RuntimeError("Could not derive a source-to-GLB coordinate transform")
    return best[1], best[2], best[3], best[4], best[0], diagonal


def weight_delta(left, right):
    names = set(left) | set(right)
    if not names:
        return 0.0, 0.0
    deltas = [abs(left.get(name, 0.0) - right.get(name, 0.0)) for name in names]
    return max(deltas), sum(deltas) / len(deltas)


def audit(fbx_path, glb_path):
    clear_scene()
    bpy.ops.import_scene.fbx(filepath=str(fbx_path.resolve()), automatic_bone_orientation=False)
    source_mesh, source_armature = find_skinned_mesh()
    source = capture_mesh(source_mesh, source_armature)

    clear_scene()
    bpy.ops.import_scene.gltf(filepath=str(glb_path.resolve()))
    glb_mesh, glb_armature = find_skinned_mesh()
    glb = capture_mesh(glb_mesh, glb_armature)

    source_bones = set(source["bone_names"])
    glb_bones = set(glb["bone_names"])
    missing_bones = sorted(source_bones - glb_bones)
    unexpected_bones = sorted(glb_bones - source_bones)

    source_tree = KDTree(len(source["positions"]))
    for index, point in enumerate(source["positions"]):
        source_tree.insert(point, index)
    source_tree.balance()

    scale, rotation, translation, extent_error, transform_score, diagonal = find_similarity_transform(
        source["positions"], glb["positions"], source_tree
    )
    position_tolerance = max(1e-6, diagonal * POSITION_TOLERANCE_SCALE)

    matched_source_indices = set()
    unmatched_glb_vertices = 0
    weight_mismatch_vertices = 0
    ambiguous_position_matches = 0
    maximum_position_error = 0.0
    total_position_error = 0.0
    maximum_weight_delta = 0.0
    total_weight_delta = 0.0
    matched_glb_vertices = 0

    for glb_index, point in enumerate(glb["positions"]):
        transformed = scale * (rotation @ point) + translation
        candidates = source_tree.find_range(transformed, position_tolerance)
        if not candidates:
            unmatched_glb_vertices += 1
            continue
        if len(candidates) > 1:
            ambiguous_position_matches += 1

        glb_weights = glb["weights"][glb_index]
        ranked = []
        for _, source_index, distance in candidates:
            max_delta, mean_delta = weight_delta(source["weights"][source_index], glb_weights)
            ranked.append((max_delta, mean_delta, distance, source_index))
        best_max_delta, best_mean_delta, best_distance, best_source_index = min(ranked)
        matched_glb_vertices += 1
        matched_source_indices.add(best_source_index)
        maximum_position_error = max(maximum_position_error, best_distance)
        total_position_error += best_distance
        maximum_weight_delta = max(maximum_weight_delta, best_max_delta)
        total_weight_delta += best_mean_delta
        if best_max_delta > WEIGHT_TOLERANCE:
            weight_mismatch_vertices += 1

    unmatched_source_vertices = source["vertex_count"] - len(matched_source_indices)
    mean_position_error = total_position_error / matched_glb_vertices if matched_glb_vertices else None
    mean_weight_delta = total_weight_delta / matched_glb_vertices if matched_glb_vertices else None
    duplicate_split_vertices = max(0, matched_glb_vertices - len(matched_source_indices))

    status = "PASS"
    if (
        missing_bones or unexpected_bones or unmatched_glb_vertices or unmatched_source_vertices
        or weight_mismatch_vertices or maximum_position_error > position_tolerance
        or maximum_weight_delta > WEIGHT_TOLERANCE or extent_error > 0.01
    ):
        status = "FAIL"

    return {
        "schema_version": 1,
        "status": status,
        "source": "official Meta MHR LOD0 FBX",
        "source_mesh": source["mesh_name"],
        "glb_mesh": glb["mesh_name"],
        "source_vertex_count": source["vertex_count"],
        "glb_vertex_count": glb["vertex_count"],
        "source_bone_count": len(source_bones),
        "glb_bone_count": len(glb_bones),
        "missing_bones": missing_bones,
        "unexpected_bones": unexpected_bones,
        "source_max_influences_per_vertex": source["max_influences"],
        "glb_max_influences_per_vertex": glb["max_influences"],
        "matched_glb_vertices": matched_glb_vertices,
        "unmatched_glb_vertices": unmatched_glb_vertices,
        "unmatched_source_vertices": unmatched_source_vertices,
        "duplicate_split_glb_vertices": duplicate_split_vertices,
        "ambiguous_position_matches": ambiguous_position_matches,
        "weight_mismatch_vertices": weight_mismatch_vertices,
        "maximum_weight_delta": maximum_weight_delta,
        "mean_weight_delta": mean_weight_delta,
        "maximum_position_error": maximum_position_error,
        "mean_position_error": mean_position_error,
        "position_tolerance": position_tolerance,
        "weight_tolerance": WEIGHT_TOLERANCE,
        "derived_glb_to_source_scale": scale,
        "derived_glb_to_source_rotation": [list(row) for row in rotation],
        "derived_glb_to_source_translation": list(translation),
        "transform_extent_relative_error": extent_error,
        "transform_sample_median_error": transform_score,
        "source_asset_modified": False,
        "glb_asset_modified": False,
        "note": "Read-only correspondence audit. Every exported vertex is matched to source geometry and its per-bone weights are compared by bone name; no weights or geometry are transferred or edited.",
    }


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--glb", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args(argv)
    report = audit(args.fbx, args.glb)
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    if report["status"] != "PASS":
        raise SystemExit(1)


if __name__ == "__main__":
    main()
