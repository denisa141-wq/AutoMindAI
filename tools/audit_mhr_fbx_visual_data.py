#!/usr/bin/env python3
"""Read-only FBX import inventory, executed by Blender in background mode.

Usage:
  blender --background --factory-startup --python tools/audit_mhr_fbx_visual_data.py -- \
    --fbx Unreal/AutoMindAICompanion/Content/Characters/MHR/SourceFBX/lod0.fbx \
    --output docs/audits/MHR_LOD0_IMPORT_DATA_AUDIT_2027-01-01.json

The script intentionally refuses interactive Blender sessions because it resets
objects in the active scene before importing the source asset.
"""

import argparse
import hashlib
import json
import sys
from pathlib import Path

import bpy


REPO_ROOT = Path(__file__).resolve().parents[1]
DEFAULT_FBX = (
    REPO_ROOT
    / "Unreal/AutoMindAICompanion/Content/Characters/MHR/SourceFBX/lod0.fbx"
)
DEFAULT_OUTPUT = REPO_ROOT / "build/mhr-audit/lod0_visual_data.json"


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fbx", type=Path, default=DEFAULT_FBX)
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    return parser.parse_args(argv)


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main() -> int:
    if not bpy.app.background:
        raise RuntimeError("Run with blender --background --factory-startup; interactive scene is not modified.")

    args = parse_args()
    fbx_path = args.fbx.expanduser().resolve()
    output_path = args.output.expanduser().resolve()
    if not fbx_path.is_file():
        raise FileNotFoundError(f"FBX file does not exist: {fbx_path}")

    # The background/factory-startup scene is disposable and contains no user work.
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    bpy.ops.import_scene.fbx(filepath=str(fbx_path), use_anim=False)

    meshes = [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]
    armatures = [obj for obj in bpy.context.scene.objects if obj.type == "ARMATURE"]
    rows = []
    for obj in meshes:
        keys = obj.data.shape_keys.key_blocks if obj.data.shape_keys else []
        by_name = {key.name: key for key in keys}
        pairs = []
        for name, key in by_name.items():
            if not name.endswith(".001"):
                continue
            base = name[:-4]
            original = by_name.get(base)
            if not original or len(original.data) != len(key.data):
                continue
            max_delta = 0.0
            sum_delta = 0.0
            changed = 0
            for first, second in zip(original.data, key.data):
                delta = (first.co - second.co).length
                max_delta = max(max_delta, delta)
                sum_delta += delta
                if delta > 1e-8:
                    changed += 1
            pairs.append(
                {
                    "base": base,
                    "duplicate": name,
                    "vertices": len(key.data),
                    "max_position_delta": max_delta,
                    "mean_position_delta": sum_delta / max(1, len(key.data)),
                    "changed_vertices": changed,
                }
            )

        materials = []
        for slot in obj.material_slots:
            material = slot.material
            materials.append(
                {
                    "name": material.name if material else None,
                    "has_nodes": bool(material and material.use_nodes),
                    "node_types": [node.type for node in material.node_tree.nodes]
                    if material and material.use_nodes
                    else [],
                }
            )
        vertices = list(obj.data.vertices)
        world_vertices = [obj.matrix_world @ vertex.co for vertex in vertices]
        bounds = None
        if world_vertices:
            bounds = {
                "min": [min(point[index] for point in world_vertices) for index in range(3)],
                "max": [max(point[index] for point in world_vertices) for index in range(3)],
            }
        rows.append(
            {
                "name": obj.name,
                "vertices": len(obj.data.vertices),
                "polygons": len(obj.data.polygons),
                "material_slots": materials,
                "uv_layers": [layer.name for layer in obj.data.uv_layers],
                "shape_key_count": len(keys),
                "shape_key_pairs": pairs,
                "shape_key_pair_equal_count": sum(
                    pair["max_position_delta"] <= 1e-8 for pair in pairs
                ),
                "shape_key_pair_nonzero_delta_count": sum(
                    pair["max_position_delta"] > 1e-8 for pair in pairs
                ),
                "world_bounds": bounds,
            }
        )

    images = [
        {"name": image.name, "filepath": image.filepath, "packed": bool(image.packed_file)}
        for image in bpy.data.images
        if image.name not in {"Render Result", "Viewer Node"}
    ]
    try:
        source_name = str(fbx_path.relative_to(REPO_ROOT))
    except ValueError:
        source_name = str(fbx_path)

    result = {
        "schema_version": 1,
        "audit_kind": "mhr_fbx_blender_import_inventory",
        "source": {
            "file": source_name,
            "size_bytes": fbx_path.stat().st_size,
            "sha256": sha256_file(fbx_path),
        },
        "blender_version": bpy.app.version_string,
        "mesh_count": len(meshes),
        "armature_count": len(armatures),
        "armatures": [
            {"name": armature.name, "bones": len(armature.data.bones)}
            for armature in armatures
        ],
        "images": images,
        "meshes": rows,
        "limitations": [
            "Read-only import inventory only; does not prove visual appearance, UE import compatibility, or facial expression quality.",
            "Equal .001 shape-key pairs are measured after Blender FBX import; this alone does not establish whether the source FBX or another importer contains independently deforming targets.",
            "Material slots and external image references are reported as imported; no material/texture reconstruction is attempted.",
        ],
    }
    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")

    summary = {
        "output": str(output_path),
        "mesh_count": result["mesh_count"],
        "armatures": result["armatures"],
        "images": result["images"],
        "meshes": [
            {
                "name": row["name"],
                "vertices": row["vertices"],
                "polygons": row["polygons"],
                "materials": row["material_slots"],
                "uv_layers": row["uv_layers"],
                "shape_key_count": row["shape_key_count"],
                "pairs_equal": row["shape_key_pair_equal_count"],
                "pairs_nonzero": row["shape_key_pair_nonzero_delta_count"],
            }
            for row in rows
        ],
    }
    print(json.dumps(summary, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
