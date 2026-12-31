#!/usr/bin/env python3
"""Build a non-destructive MHR LOD0 GLB preview for Qt Quick 3D.

Run under Blender:
  blender -b --python tools/build_mhr_glb_preview.py -- --fbx .../lod0.fbx --out assets/avatar/automindai_mhr126_lod0_preview.glb

The source FBX is read-only. Exact duplicate shape keys named *.001 are
removed from the export copy only after vertex-by-vertex equality is proven.
No animation clip is fabricated. The result is a display preview, not a
production-ready semantic face rig.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import sys
from pathlib import Path

import bpy


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def remove_exact_duplicate_shape_keys(mesh):
    keys = mesh.data.shape_keys
    if not keys:
        raise RuntimeError("The source mesh has no shape keys")
    blocks = keys.key_blocks
    removed = []
    for key in list(blocks)[1:]:
        if not key.name.endswith(".001"):
            continue
        base_name = key.name[:-4]
        base = blocks.get(base_name)
        if base is None or len(base.data) != len(key.data):
            raise RuntimeError(f"Cannot verify duplicate shape key {key.name}")
        max_delta = 0.0
        for a, b in zip(base.data, key.data):
            max_delta = max(max_delta, (a.co - b.co).length)
        if max_delta > 1e-8:
            raise RuntimeError(
                f"Shape key {key.name} is not an exact duplicate of {base_name}: "
                f"max vertex delta={max_delta}"
            )
        removed.append({"name": key.name, "duplicate_of": base_name,
                        "max_vertex_delta": max_delta})
        # Blender 3.x exposes shape-key removal on the Object, not the
        # key_blocks collection.
        mesh.shape_key_remove(key)
    remaining = [key.name for key in blocks if key.name != "Basis"]
    return removed, remaining


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args(argv)
    if not bpy.app.background:
        raise RuntimeError("Run with blender --background --factory-startup; interactive scene is not modified.")
    try:
        import numpy  # noqa: F401 - required by Blender's bundled glTF exporter
    except ImportError as exc:
        raise RuntimeError(
            "Blender glTF exporter dependency 'numpy' is missing from this Blender Python. "
            "Install a NumPy wheel compatible with the bundled Python or use a Blender build "
            "with its glTF exporter dependencies installed; the scene has not been modified."
        ) from exc
    repo_root = Path(__file__).resolve().parents[1]
    source = args.fbx.resolve(strict=True)
    output = args.out.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    source_hash = sha256(source)

    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.fbx(filepath=str(source), use_anim=False)

    meshes = [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]
    rigs = [obj for obj in bpy.context.scene.objects if obj.type == "ARMATURE"]
    if len(meshes) != 1 or len(rigs) != 1:
        raise RuntimeError(
            f"Expected exactly one mesh and one armature; got {len(meshes)} mesh(es), "
            f"{len(rigs)} armature(s)"
        )
    mesh, rig = meshes[0], rigs[0]
    modifiers = [m for m in mesh.modifiers if m.type == "ARMATURE" and m.object == rig]
    if not modifiers:
        raise RuntimeError("The body mesh is not bound to the imported MHR armature")
    if len(rig.data.bones) != 126:
        raise RuntimeError(f"Expected 126 MHR bones, got {len(rig.data.bones)}")

    removed, morph_names = remove_exact_duplicate_shape_keys(mesh)
    if len(morph_names) != 117:
        raise RuntimeError(f"Expected 117 unique morph targets, got {len(morph_names)}")
    expected_names = [f"shape_{index}" for index in range(117)]
    if morph_names != expected_names:
        raise RuntimeError("The unique morph target names do not match shape_0..shape_116")

    basis = mesh.data.shape_keys.key_blocks.get("Basis")
    if basis is None:
        raise RuntimeError("The imported mesh has no Basis shape key")
    morph_deltas = []
    for name in expected_names:
        key = mesh.data.shape_keys.key_blocks.get(name)
        if key is None or len(key.data) != len(basis.data):
            raise RuntimeError(f"Missing or incompatible native morph target: {name}")
        max_delta = 0.0
        changed_vertices = 0
        for base_point, target_point in zip(basis.data, key.data):
            delta = (base_point.co - target_point.co).length
            max_delta = max(max_delta, delta)
            if delta > 1e-8:
                changed_vertices += 1
        morph_deltas.append({
            "name": name,
            "max_basis_delta": max_delta,
            "changed_vertices": changed_vertices,
        })
    gaze_names = [f"shape_{index}" for index in range(59, 67)]
    missing_gaze = [
        row["name"] for row in morph_deltas
        if row["name"] in gaze_names and row["changed_vertices"] == 0
    ]
    if missing_gaze:
        raise RuntimeError(f"Expected nonzero MHR gaze target deltas, but found zero: {missing_gaze}")

    # The source FBX has no material slots. This neutral preview material exists
    # only in the generated GLB; it is not represented as an upstream Meta asset.
    if len(mesh.data.materials) == 0:
        material = bpy.data.materials.new(name="AutoMindAI_MHR_Preview_NeutralSkin")
        material.diffuse_color = (0.62, 0.43, 0.36, 1.0)
        material.use_nodes = True
        principled = material.node_tree.nodes.get("Principled BSDF")
        if principled:
            principled.inputs["Base Color"].default_value = (0.62, 0.43, 0.36, 1.0)
            principled.inputs["Roughness"].default_value = 0.58
        mesh.data.materials.append(material)

    # Export an isolated working copy containing the skinned mesh and armature.
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    mesh.select_set(True)
    bpy.context.view_layer.objects.active = mesh
    result = bpy.ops.export_scene.gltf(
        filepath=str(output),
        export_format="GLB",
        use_selection=True,
        export_yup=True,
        export_apply=False,
        export_skins=True,
        export_all_influences=True,
        export_morph=True,
        export_animations=False,
        export_materials="EXPORT",
        export_extras=True,
    )
    if "FINISHED" not in result or not output.is_file() or output.stat().st_size <= 0:
        raise RuntimeError(f"glTF export failed: {result}")

    try:
        source_ref = str(source.relative_to(repo_root))
    except ValueError:
        source_ref = str(source)
    try:
        output_ref = str(output.relative_to(repo_root))
    except ValueError:
        output_ref = str(output)

    report = {
        "status": "PREVIEW_EXPORTED",
        "source_fbx": source_ref,
        "source_fbx_sha256": source_hash,
        "output_glb": output_ref,
        "output_glb_sha256": sha256(output),
        "output_bytes": output.stat().st_size,
        "blender_version": bpy.app.version_string,
        "mesh_name": mesh.name,
        "vertex_count": len(mesh.data.vertices),
        "polygon_count": len(mesh.data.polygons),
        "bone_count": len(rig.data.bones),
        "unique_morph_target_count": len(morph_names),
        "morph_target_names": morph_names,
        "morph_target_deltas_vs_basis": morph_deltas,
        "nonzero_morph_target_count": sum(row["changed_vertices"] > 0 for row in morph_deltas),
        "gaze_targets_59_to_66_nonzero": all(
            row["changed_vertices"] > 0 for row in morph_deltas if row["name"] in gaze_names
        ),
        "removed_exact_duplicate_shape_keys": removed,
        "preview_material": "AutoMindAI_MHR_Preview_NeutralSkin",
        "preview_material_is_synthetic": True,
        "source_modified": False,
        "preview_generated": True,
        "limitations": [
            "The GLB contains the source body mesh only: no separate eye, teeth, tongue or hair meshes.",
            "The five tongue bones are present in the skeleton but have no vertex-group weights in the source body mesh.",
            "MHR 72 facial expression keys remain generic shape_45..shape_116; the GLB is not wired to AutoMindAI semantic facial controls.",
            "No facial animation clip was fabricated or exported.",
            "The neutral preview material is generated locally and is not an upstream Meta material or texture.",
            "Only .001 shape-key duplicates with identical vertex coordinates are removed from the export copy; source FBX is never modified.",
            "Unreal Engine import, bind pose, visual deformations, groom, physics and device rendering still require target-runtime validation."
        ],
    }
    report_path = output.with_suffix(".report.json")
    report_path.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n",
                           encoding="utf-8")
    print(json.dumps({key: report[key] for key in (
        "status", "output_glb", "output_bytes", "output_glb_sha256",
        "bone_count", "unique_morph_target_count", "nonzero_morph_target_count",
        "gaze_targets_59_to_66_nonzero", "removed_exact_duplicate_shape_keys",
        "source_modified", "preview_generated"
    )}, ensure_ascii=False))


if __name__ == "__main__":
    main()
