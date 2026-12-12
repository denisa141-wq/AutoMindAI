"""Blender FBX import audit for the official Meta MHR asset bundle."""
import argparse
import json
import sys
from pathlib import Path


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
                "armature_modifiers": [
                    mod.object.name for mod in obj.modifiers
                    if mod.type == "ARMATURE" and mod.object
                ],
            })
        rig_rows = [{
            "name": rig.name,
            "bone_count": len(rig.data.bones),
            "bones": [bone.name for bone in rig.data.bones],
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
        "note": "Import structure only; vertex weights, corrective deformation and UE5 compatibility require separate review.",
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
