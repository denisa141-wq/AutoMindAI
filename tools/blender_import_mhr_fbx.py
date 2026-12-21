"""Blender FBX import audit for the official Meta MHR asset bundle."""
import argparse
import json
import math
import sys
from pathlib import Path


def weight_stats(obj):
    sums = []
    influences = []
    unweighted = 0
    non_finite = 0
    for vertex in obj.data.vertices:
        total = 0.0
        count = 0
        for assignment in vertex.groups:
            weight = float(assignment.weight)
            if not math.isfinite(weight):
                non_finite += 1
                continue
            total += weight
            if weight > 1e-8:
                count += 1
        sums.append(total)
        influences.append(count)
        if count == 0:
            unweighted += 1
    if not sums:
        return {"vertex_count": 0, "unweighted_vertices": 0, "non_finite_weights": non_finite}
    return {
        "vertex_count": len(sums),
        "unweighted_vertices": unweighted,
        "non_finite_weights": non_finite,
        "weight_sum_min": min(sums),
        "weight_sum_max": max(sums),
        "weight_sum_mean": sum(sums) / len(sums),
        "vertices_sum_within_1e_3": sum(abs(value - 1.0) <= 1e-3 for value in sums),
        "max_influences_per_vertex": max(influences),
        "influence_count_histogram": {
            str(count): influences.count(count) for count in sorted(set(influences))
        },
    }


def bone_influence_stats(obj, rig):
    """Report per-bone skin influence without changing vertex groups or weights."""
    group_by_index = {group.index: group.name for group in obj.vertex_groups}
    bone_names = {bone.name for bone in rig.data.bones}
    stats = {
        name: {
            "weighted_vertex_count": 0,
            "total_weight": 0.0,
            "max_vertex_weight": 0.0,
            "weighted_vertices_local_bounds": None,
        }
        for name in sorted(bone_names)
    }
    for vertex in obj.data.vertices:
        for assignment in vertex.groups:
            name = group_by_index.get(assignment.group)
            if name not in stats:
                continue
            weight = float(assignment.weight)
            if not math.isfinite(weight) or weight <= 1e-8:
                continue
            row = stats[name]
            row["weighted_vertex_count"] += 1
            row["total_weight"] += weight
            row["max_vertex_weight"] = max(row["max_vertex_weight"], weight)
            bounds = row["weighted_vertices_local_bounds"]
            point = [float(v) for v in vertex.co]
            if bounds is None:
                row["weighted_vertices_local_bounds"] = {
                    "min": point[:], "max": point[:]
                }
            else:
                for axis in range(3):
                    bounds["min"][axis] = min(bounds["min"][axis], point[axis])
                    bounds["max"][axis] = max(bounds["max"][axis], point[axis])

    for row in stats.values():
        row["total_weight"] = round(row["total_weight"], 8)
        row["max_vertex_weight"] = round(row["max_vertex_weight"], 8)
        if row["weighted_vertices_local_bounds"] is not None:
            for key in ("min", "max"):
                row["weighted_vertices_local_bounds"][key] = [
                    round(value, 8)
                    for value in row["weighted_vertices_local_bounds"][key]
                ]

    foot_chain = (
        "foot", "talocrural", "subtalar", "transversetarsal", "ball"
    )
    bilateral = {}
    for side in ("l", "r"):
        bilateral[side] = {
            bone: stats.get(f"{side}_{bone}")
            for bone in foot_chain
        }
    return {
        "per_bone": stats,
        "bilateral_foot_chain": bilateral,
        "note": (
            "Counts and bounds describe vertices with non-zero weights in each "
            "named vertex group. Bounds are mesh-local. This is influence "
            "coverage, not proof of anatomical correctness or deformation quality."
        ),
    }



def bone_geometry_diagnostics(rig, short_bone_threshold=1e-4):
    """Report rest-bone geometry in armature-local scene units; never edits the rig.

    A short segment is a review flag only. Scene units are intentionally not
    labelled as millimetres because FBX unit metadata/import scale must be
    confirmed independently.
    """
    rows = []
    for bone in rig.data.bones:
        length = float(bone.length)
        children = sorted(child.name for child in bone.children)
        rows.append({
            "name": bone.name,
            "parent": bone.parent.name if bone.parent else None,
            "children": children,
            "length_armature_local_scene_units": length,
            "head_local": [float(value) for value in bone.head_local],
            "tail_local": [float(value) for value in bone.tail_local],
            "connected_to_parent": bool(bone.use_connect),
            "deform_enabled": bool(bone.use_deform),
            "short_segment_review_flag": length < short_bone_threshold,
        })
    short_names = sorted(row["name"] for row in rows if row["short_segment_review_flag"])
    return {
        "coordinate_frame": "armature_local",
        "length_unit": "Blender scene units; physical unit not asserted",
        "short_bone_threshold_scene_units": short_bone_threshold,
        "bone_count": len(rows),
        "short_segment_count": len(short_names),
        "short_segment_names": short_names,
        "bones": rows,
        "policy": "Short segments are review flags, not automatic defects; no rig edits are performed.",
    }


def main():
    import bpy
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser()
    parser.add_argument("--assets", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args(argv)
    args.out.mkdir(parents=True, exist_ok=True)
    reports = []
    reference_bones = None
    for lod in range(7):
        source = args.assets / f"lod{lod}.fbx"
        if not source.is_file():
            raise FileNotFoundError(source)
        bpy.ops.object.select_all(action="SELECT")
        bpy.ops.object.delete(use_global=False)
        bpy.ops.import_scene.fbx(filepath=str(source.resolve()), use_anim=False)
        meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
        rigs = [o for o in bpy.context.scene.objects if o.type == "ARMATURE"]
        rig_bone_names = set(rigs[0].data.bones.keys()) if len(rigs) == 1 else set()
        mesh_rows = []
        for obj in meshes:
            groups = [group.name for group in obj.vertex_groups]
            shape_keys = []
            if obj.data.shape_keys:
                shape_keys = [key.name for key in obj.data.shape_keys.key_blocks if key.name != "Basis"]
            mesh_rows.append({
                "name": obj.name,
                "vertices": len(obj.data.vertices),
                "polygons": len(obj.data.polygons),
                "vertex_groups": len(groups),
                "vertex_group_names": groups,
                "shape_keys": shape_keys,
                "vertex_weight_stats": weight_stats(obj),
                "bone_influence_stats": bone_influence_stats(obj, rigs[0]) if len(rigs) == 1 else None,
                "vertex_groups_without_bones": sorted(set(groups) - rig_bone_names),
                "bones_without_vertex_groups": sorted(rig_bone_names - set(groups)),
                "armature_modifiers": [
                    mod.object.name for mod in obj.modifiers
                    if mod.type == "ARMATURE" and mod.object
                ],
            })
        rig_rows = [{
            "name": rig.name,
            "bone_count": len(rig.data.bones),
            "bones": [bone.name for bone in rig.data.bones],
            "bone_hierarchy": [
                {"name": bone.name, "parent": bone.parent.name if bone.parent else None}
                for bone in rig.data.bones
            ],
            "bone_geometry_diagnostics": bone_geometry_diagnostics(rig),
            "root_bones": [bone.name for bone in rig.data.bones if bone.parent is None],
        } for rig in rigs]
        bone_sets = [set(rig["bones"]) for rig in rig_rows]
        bone_names_consistent = bool(bone_sets) and all(names == bone_sets[0] for names in bone_sets)
        if reference_bones is None and rig_rows:
            reference_bones = set(rig_rows[0]["bones"])
        report = {
            "lod": lod,
            "source": source.name,
            "blender_version": bpy.app.version_string,
            "mesh_count": len(meshes),
            "armature_count": len(rigs),
            "meshes": mesh_rows,
            "armatures": rig_rows,
            "checks": {
                "has_mesh": bool(meshes),
                "has_armature": bool(rigs),
                "mesh_bound_to_armature": any(m["armature_modifiers"] for m in mesh_rows),
                "bone_names_consistent_with_other_armatures_in_lod": bone_names_consistent,
                "bone_count": rig_rows[0]["bone_count"] if len(rig_rows) == 1 else None,
            },
        }
        report["status"] = (
            "PASS_IMPORT" if report["checks"]["has_mesh"] and report["checks"]["has_armature"]
            and report["checks"]["mesh_bound_to_armature"] and bone_names_consistent
            else "FAIL_IMPORT"
        )
        reports.append(report)
        (args.out / f"mhr_lod{lod}_blender_report.json").write_text(
            json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
        )
    summary = {
        "blender_version": bpy.app.version_string,
        "lod_reports": reports,
        "all_lods_imported": all(row["status"] == "PASS_IMPORT" for row in reports),
        "all_meshes_armature_bound": all(
            row["checks"]["mesh_bound_to_armature"] for row in reports
        ),
        "bone_counts": {
            str(row["lod"]): [rig["bone_count"] for rig in row["armatures"]]
            for row in reports
        },
        "all_lods_share_same_bone_names": bool(reference_bones) and all(
            set(rig["bones"]) == reference_bones
            for row in reports for rig in row["armatures"]
        ),
        "note": "Import structure and vertex weight statistics; visual deformation and UE5 compatibility require separate review.",
    }
    (args.out / "mhr_blender_import_summary.json").write_text(
        json.dumps(summary, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )
    print(json.dumps({
        "all_lods_imported": summary["all_lods_imported"],
        "all_meshes_armature_bound": summary["all_meshes_armature_bound"],
        "bone_counts": summary["bone_counts"],
        "all_lods_share_same_bone_names": summary["all_lods_share_same_bone_names"],
    }))
    return 0 if summary["all_lods_imported"] and summary["all_lods_share_same_bone_names"] else 3


if __name__ == "__main__":
    raise SystemExit(main())
