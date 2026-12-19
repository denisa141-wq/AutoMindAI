#!/usr/bin/env python3
"""Read-only Blender audit for the imported official Meta MHR LOD0 baseline scene.

The script opens an existing .blend file, inspects its native rig, mesh binding,
vertex weights and facial shape keys, then writes only a JSON report outside the
source scene. It never edits objects, weights, materials, transforms or saves the
opened scene.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import sys
from pathlib import Path

import bpy

REPO_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO_ROOT))

from tools.learning.avatar_realism.scene_audit_contract import validate_scene_report


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    parser = argparse.ArgumentParser()
    parser.add_argument("--scene", type=Path, required=True)
    parser.add_argument("--rig-manifest", type=Path, required=True)
    parser.add_argument("--expression-map", type=Path, required=True)
    parser.add_argument("--expression-catalog", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    return parser.parse_args(argv)


def read_json(path: Path):
    return json.loads(path.read_text(encoding="utf-8"))


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def inspect_scene():
    armatures = [obj for obj in bpy.context.scene.objects if obj.type == "ARMATURE"]
    rig = armatures[0] if len(armatures) == 1 else None
    bones = list(rig.data.bones) if rig else []
    bone_names = [bone.name for bone in bones]
    root_bones = [bone.name for bone in bones if bone.parent is None]
    jaw = rig.data.bones.get("c_jaw") if rig else None

    meshes = [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]
    skinned_meshes = []
    unbound_weighted_mesh_count = 0
    unweighted_vertices = 0
    invalid_weight_values = 0
    dangling_vertex_groups = 0
    non_normalized_vertices = 0
    max_weight_sum_error = 0.0
    shape_key_names = set()

    bone_name_set = set(bone_names)
    for mesh in meshes:
        if mesh.data.shape_keys:
            shape_key_names.update(
                key.name for key in mesh.data.shape_keys.key_blocks[1:]
            )

        armature_modifiers = [
            modifier for modifier in mesh.modifiers
            if modifier.type == "ARMATURE" and rig is not None
            and modifier.object == rig
        ]
        if armature_modifiers:
            skinned_meshes.append(mesh)
        elif mesh.vertex_groups:
            unbound_weighted_mesh_count += 1

        group_names = [group.name for group in mesh.vertex_groups]
        used_group_indices = set()
        for vertex in mesh.data.vertices:
            total = 0.0
            has_positive_weight = False
            for membership in vertex.groups:
                if membership.group >= len(group_names):
                    invalid_weight_values += 1
                    continue
                used_group_indices.add(membership.group)
                weight = float(membership.weight)
                if not math.isfinite(weight) or weight < 0.0 or weight > 1.000001:
                    invalid_weight_values += 1
                    continue
                if weight > 0.0:
                    has_positive_weight = True
                    total += weight
            if not has_positive_weight:
                unweighted_vertices += 1
            else:
                deviation = abs(total - 1.0)
                max_weight_sum_error = max(max_weight_sum_error, deviation)
                if deviation > 1.0e-3:
                    non_normalized_vertices += 1

        for index in used_group_indices:
            if group_names[index] not in bone_name_set:
                dangling_vertex_groups += 1

    return {
        "blender_version": bpy.app.version_string,
        "armature_count": len(armatures),
        "armature_name": rig.name if rig else None,
        "bone_count": len(bones),
        "bone_names": bone_names,
        "root_bones": root_bones,
        "jaw_parent": jaw.parent.name if jaw and jaw.parent else None,
        "mesh_count": len(meshes),
        "skinned_mesh_count": len(skinned_meshes),
        "unbound_weighted_mesh_count": unbound_weighted_mesh_count,
        "skinned_mesh_names": [mesh.name for mesh in skinned_meshes],
        "unweighted_vertices": unweighted_vertices,
        "invalid_weight_values": invalid_weight_values,
        "dangling_vertex_groups": dangling_vertex_groups,
        "non_normalized_vertices": non_normalized_vertices,
        "max_weight_sum_error": max_weight_sum_error,
        "shape_key_names": sorted(shape_key_names),
        "source_asset_mutation": "none",
        "scene_saved": False,
    }


def main() -> int:
    args = parse_args()
    for path in (args.scene, args.rig_manifest, args.expression_map, args.expression_catalog):
        if not path.is_file():
            raise FileNotFoundError(path)

    rig_manifest = read_json(args.rig_manifest)
    expression_map = read_json(args.expression_map)
    expression_catalog = read_json(args.expression_catalog)
    scene_hash = sha256_file(args.scene)

    bpy.ops.wm.open_mainfile(filepath=str(args.scene.resolve()))
    report = inspect_scene()
    report["scene_file"] = args.scene.name
    report["scene_sha256_before_audit"] = scene_hash
    errors, warnings = validate_scene_report(report, rig_manifest, expression_map, expression_catalog)
    report["errors"] = errors
    report["warnings"] = warnings
    report["status"] = "FAIL" if errors else ("PASS_WITH_WARNINGS" if warnings else "PASS")

    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(
        json.dumps(report, indent=2, ensure_ascii=False) + "\n",
        encoding="utf-8",
    )
    print(json.dumps(report, ensure_ascii=False))
    return 2 if errors else 0


if __name__ == "__main__":
    raise SystemExit(main())
