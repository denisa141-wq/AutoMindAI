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
    for lod in range(7):
        source = args.assets / f"lod{lod}.fbx"
        if not source.is_file():
            raise FileNotFoundError(source)
        bpy.ops.object.select_all(action="SELECT")
        bpy.ops.object.delete(use_global=False)
        bpy.ops.import_scene.fbx(filepath=str(source.resolve()), use_anim=False)
        meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
        rigs = [o for o in bpy.context.scene.objects if o.type == "ARMATURE"]
        mesh_rows = [{
            "name": obj.name,
            "vertices": len(obj.data.vertices),
            "polygons": len(obj.data.polygons),
            "vertex_groups": len(obj.vertex_groups),
            "armature_modifiers": [
                mod.object.name for mod in obj.modifiers
                if mod.type == "ARMATURE" and mod.object
            ],
        } for obj in meshes]
        rig_rows = [{
            "name": rig.name,
            "bone_count": len(rig.data.bones),
            "bones": [bone.name for bone in rig.data.bones],
            "root_bones": [bone.name for bone in rig.data.bones if bone.parent is None],
        } for rig in rigs]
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
                "has_127_bone_armature": any(r["bone_count"] == 127 for r in rig_rows),
            },
        }
        report["status"] = (
            "PASS_IMPORT" if report["checks"]["has_mesh"] and report["checks"]["has_armature"]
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
        "note": "Import structure only; visual skinning, corrective deformation and UE5 compatibility require separate review.",
    }
    (args.out / "mhr_blender_import_summary.json").write_text(
        json.dumps(summary, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )
    print(json.dumps({
        "all_lods_imported": summary["all_lods_imported"],
        "all_meshes_armature_bound": summary["all_meshes_armature_bound"],
        "bone_counts": {
            str(row["lod"]): [rig["bone_count"] for rig in row["armatures"]]
            for row in reports
        },
    }))
    return 0 if summary["all_lods_imported"] else 3


if __name__ == "__main__":
    raise SystemExit(main())
