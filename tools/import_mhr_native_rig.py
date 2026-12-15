#!/usr/bin/env python3
"""Import the supplied MHR FBX LODs in Blender and validate the native rigs."""
import bpy
import sys
import json
import hashlib
from pathlib import Path


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
if len(args) != 2:
    raise SystemExit(
        "Usage: blender --background --python tools/import_mhr_native_rig.py "
        "-- <fbx-dir> <output-dir>"
    )

asset_dir, out_dir = map(Path, args)
out_dir.mkdir(parents=True, exist_ok=True)
report = {
    "schema_version": 3,
    "source": "Meta MHR supplied FBX assets",
    "operation": "native_import_and_cross_lod_validation_no_rig_rebuild",
    "lods": [],
    "errors": [],
    "warnings": [],
}
baseline = None

for lod in range(7):
    fbx = asset_dir / f"lod{lod}.fbx"
    if not fbx.is_file():
        report["errors"].append(f"Missing {fbx.name}")
        continue

    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(fbx), automatic_bone_orientation=False)
    imported = [obj for obj in bpy.data.objects if obj not in before]
    armatures = [obj for obj in imported if obj.type == "ARMATURE"]
    meshes = [obj for obj in imported if obj.type == "MESH"]

    if len(armatures) != 1:
        report["errors"].append(
            f"LOD{lod}: expected exactly one armature, got {len(armatures)}"
        )
    if not meshes:
        report["errors"].append(f"LOD{lod}: no mesh imported")

    armature = armatures[0] if len(armatures) == 1 else None
    bones = {}
    roots = []
    if armature:
        bones = {
            bone.name: (bone.parent.name if bone.parent else None)
            for bone in armature.data.bones
        }
        roots = [name for name, parent in bones.items() if parent is None]
        if len(roots) != 1:
            report["errors"].append(f"LOD{lod}: expected one root bone, got {roots}")

    mesh_data = []
    for mesh in meshes:
        unweighted = sum(
            1 for vertex in mesh.data.vertices
            if not any(
                group.group < len(mesh.vertex_groups) and group.weight > 0
                for group in vertex.groups
            )
        )
        shape_keys = (
            len(mesh.data.shape_keys.key_blocks) - 1
            if mesh.data.shape_keys else 0
        )
        mesh_data.append({
            "name": mesh.name,
            "vertices": len(mesh.data.vertices),
            "polygons": len(mesh.data.polygons),
            "vertex_groups": len(mesh.vertex_groups),
            "shape_keys": shape_keys,
            "unweighted_vertices": unweighted,
        })
        if unweighted:
            report["errors"].append(
                f"LOD{lod}/{mesh.name}: {unweighted} unweighted vertices"
            )
        if armature:
            missing = sorted({
                group.name for group in mesh.vertex_groups
                if group.name not in bones
            })
            if missing:
                report["errors"].append(
                    f"LOD{lod}/{mesh.name}: vertex groups without bones: {missing[:12]}"
                )

    signature = {"bone_names": sorted(bones), "hierarchy": bones}
    if baseline is None and armature:
        baseline = signature
    elif armature and signature != baseline:
        report["errors"].append(
            f"LOD{lod}: bone names or parent hierarchy differ from LOD0"
        )

    report["lods"].append({
        "lod": lod,
        "file": fbx.name,
        "sha256": sha256(fbx),
        "armatures": len(armatures),
        "bones": len(bones),
        "roots": roots,
        "hierarchy_matches_lod0": (
            signature == baseline if armature and baseline else False
        ),
        "meshes": mesh_data,
    })
    bpy.ops.wm.save_as_mainfile(
        filepath=str(out_dir / f"MHR_LOD{lod}_native.blend")
    )

report["status"] = (
    "PASS" if len(report["lods"]) == 7 and not report["errors"] else "FAIL"
)
(out_dir / "mhr_native_import_report.json").write_text(
    json.dumps(report, indent=2) + "\n", encoding="utf-8"
)
print(json.dumps(report, indent=2))
if report["status"] != "PASS":
    raise SystemExit(2)
