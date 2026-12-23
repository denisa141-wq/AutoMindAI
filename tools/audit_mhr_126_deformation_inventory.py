"""Read-only inventory of all 126 Meta MHR bones and their skin influence."""
import argparse
import json
import math
import sys
from pathlib import Path

import bpy

EXPECTED_BONES = 126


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

    armatures = [o for o in bpy.context.scene.objects if o.type == "ARMATURE"]
    if len(armatures) != 1:
        raise RuntimeError(f"Expected exactly one armature, found {len(armatures)}")
    armature = armatures[0]
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"
              and any(m.type == "ARMATURE" and m.object == armature for m in o.modifiers)]
    if len(meshes) != 1:
        raise RuntimeError(f"Expected exactly one skinned mesh, found {len(meshes)}")
    mesh = meshes[0]
    bones = list(armature.data.bones)
    if len(bones) != EXPECTED_BONES:
        raise RuntimeError(f"Expected {EXPECTED_BONES} bones, found {len(bones)}")
    names = [b.name for b in bones]
    if len(set(names)) != EXPECTED_BONES:
        raise RuntimeError("Bone names are not unique")

    group_by_index = {g.index: g.name for g in mesh.vertex_groups}
    accum = {name: {"influenced_vertices": 0, "total_weight": 0.0,
                    "min_weight": None, "max_weight": None} for name in names}
    unbound_group_names = sorted(set(group_by_index.values()) - set(names))
    non_finite = 0
    negative = 0
    per_vertex_influence_counts = []
    zero_influence_vertices = 0
    weight_sum_min = None
    weight_sum_max = None

    for vertex in mesh.data.vertices:
        influence_count = 0
        total = 0.0
        for assignment in vertex.groups:
            group_name = group_by_index.get(assignment.group)
            weight = float(assignment.weight)
            if not math.isfinite(weight):
                non_finite += 1
                continue
            if weight < 0.0:
                negative += 1
            if weight <= 0.0 or group_name not in accum:
                continue
            item = accum[group_name]
            item["influenced_vertices"] += 1
            item["total_weight"] += weight
            item["min_weight"] = weight if item["min_weight"] is None else min(item["min_weight"], weight)
            item["max_weight"] = weight if item["max_weight"] is None else max(item["max_weight"], weight)
            influence_count += 1
            total += weight
        per_vertex_influence_counts.append(influence_count)
        if influence_count == 0:
            zero_influence_vertices += 1
        weight_sum_min = total if weight_sum_min is None else min(weight_sum_min, total)
        weight_sum_max = total if weight_sum_max is None else max(weight_sum_max, total)

    report_bones = {}
    for bone in sorted(bones, key=lambda b: b.name):
        item = accum[bone.name]
        group_exists = mesh.vertex_groups.get(bone.name) is not None
        influenced = item["influenced_vertices"]
        total_vertices = len(mesh.data.vertices)
        report_bones[bone.name] = {
            "parent": bone.parent.name if bone.parent else None,
            "connected": bool(bone.use_connect),
            "use_deform": bool(bone.use_deform),
            "vertex_group_present": group_exists,
            "influenced_vertices": influenced,
            "coverage_ratio": round(influenced / max(1, total_vertices), 9),
            "total_weight": round(item["total_weight"], 9),
            "mean_weight_on_influenced_vertices": round(item["total_weight"] / influenced, 9) if influenced else None,
            "min_weight": round(item["min_weight"], 9) if item["min_weight"] is not None else None,
            "max_weight": round(item["max_weight"], 9) if item["max_weight"] is not None else None,
            "classification": (
                "DEFORM_INFLUENCES_MESH" if bone.use_deform and influenced > 0 else
                "DEFORM_FLAG_NO_INFLUENCE" if bone.use_deform else
                "NON_DEFORM_WITH_GROUP_INFLUENCE" if influenced > 0 else
                "NON_DEFORM_NO_INFLUENCE"
            ),
        }

    deform_bones = sum(1 for b in bones if b.use_deform)
    influenced_bones = sum(1 for v in report_bones.values() if v["influenced_vertices"] > 0)
    report = {
        "status": "PASS" if not non_finite and not negative and zero_influence_vertices == 0 else "REVIEW_REQUIRED",
        "source": args.fbx.name,
        "armature": armature.name,
        "mesh": mesh.name,
        "bone_count": len(bones),
        "vertex_count": len(mesh.data.vertices),
        "vertex_group_count": len(mesh.vertex_groups),
        "summary": {
            "use_deform_true": deform_bones,
            "bones_with_any_skin_influence": influenced_bones,
            "deform_bones_with_no_influence": sum(1 for b in bones if b.use_deform and report_bones[b.name]["influenced_vertices"] == 0),
            "non_deform_bones_with_influence": sum(1 for b in bones if not b.use_deform and report_bones[b.name]["influenced_vertices"] > 0),
            "bones_without_vertex_group": sum(1 for b in bones if mesh.vertex_groups.get(b.name) is None),
            "unmatched_vertex_groups": unbound_group_names,
            "vertices_without_positive_influence": zero_influence_vertices,
            "non_finite_weights": non_finite,
            "negative_weights": negative,
            "vertex_influence_count_min": min(per_vertex_influence_counts) if per_vertex_influence_counts else 0,
            "vertex_influence_count_max": max(per_vertex_influence_counts) if per_vertex_influence_counts else 0,
            "vertex_weight_sum_min": round(weight_sum_min, 9) if weight_sum_min is not None else None,
            "vertex_weight_sum_max": round(weight_sum_max, 9) if weight_sum_max is not None else None,
        },
        "bones": report_bones,
        "interpretation": {
            "classification_is_mechanical_only": True,
            "does_not_infer_anatomical_role": True,
            "does_not_modify_source": True,
            "note": "use_deform, group existence and non-zero weights are reported independently. A no-influence bone is not automatically an error; review its hierarchy and intended rig role."
        },
    }
    args.out.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report))


if __name__ == "__main__":
    main()
