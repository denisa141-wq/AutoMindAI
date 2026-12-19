#!/usr/bin/env python3
"""Build non-destructive anatomy gap reference FBX assets in Blender 4.2+.

The script compares source catalogs by FMA IDs, extracts only structures absent
from the pinned Écorché baseline, and keeps every donor model outside MHR-126.
All outputs are static reference meshes; no source rig is attached to AutoMindAI.
"""
from __future__ import annotations

import argparse
import collections
import hashlib
import json
import math
import sys
import struct
from pathlib import Path

import bpy  # type: ignore
from mathutils import Matrix, Vector  # type: ignore

EXPECTED = {
    "bodyexplorer_anatomy_meshes": 467,
    "bodyexplorer_bone_meshes": 201,
    "bodyexplorer_missing_fma_ids": 93,
    "bodyexplorer_missing_fma_records": 106,
    "bodyexplorer_missing_name_only_records": 4,
    "bodyexplorer_missing_bones": 3,
    "bodyexplorer_missing_bone_mesh_records": 6,
    "bodyexplorer_optional_bone_fma": 2,
    "bodyexplorer_optional_bone_mesh_records": 4,
    "open_anatomy_catalog_entries": 147,
    "open_anatomy_female_meshes": 133,
    "human_muscle_rig_structures": 261,
    "human_muscle_rig_joints": 76,
}

FEMALE_NODE_REQUIREMENTS = {
    "breast_l", "breast_r", "uterus", "ovary_l", "ovary_r",
    "fallopian_tubes", "vagina", "pelvic_floor",
}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser()
    parser.add_argument("--ecorche-catalog", required=True, type=Path)
    parser.add_argument("--gap-inventory", required=True, type=Path)
    parser.add_argument("--skeleton-inventory", required=True, type=Path)
    parser.add_argument("--female-source-map", required=True, type=Path)
    parser.add_argument("--bodyexplorer-anatomy", required=True, type=Path)
    parser.add_argument("--bodyexplorer-mapping", required=True, type=Path)
    parser.add_argument("--bodyexplorer-skeleton", required=True, type=Path)
    parser.add_argument("--bodyexplorer-bones", required=True, type=Path)
    parser.add_argument("--human-muscle-rig", required=True, type=Path)
    parser.add_argument("--human-muscle-rig-metadata", required=True, type=Path)
    parser.add_argument("--open-anatomy-female", required=True, type=Path)
    parser.add_argument("--open-anatomy-catalog", required=True, type=Path)
    parser.add_argument("--output-dir", required=True, type=Path)
    parser.add_argument("--report", required=True, type=Path)
    # Blender keeps its own command-line arguments in sys.argv. Arguments
    # intended for this script are placed after Blender's "--" separator.
    # Parse only that suffix; otherwise argparse sees no required options.
    try:
        separator = sys.argv.index("--")
    except ValueError:
        argv = []
    else:
        argv = sys.argv[separator + 1:]
    return parser.parse_args(argv)


def read_json(path: Path):
    return json.loads(path.read_text(encoding="utf-8"))


def validate_glb(path: Path) -> dict:
    data = path.read_bytes()
    if len(data) < 20:
        raise ValueError(f"{path.name}: GLB is truncated")
    magic, version, declared = struct.unpack_from("<4sII", data, 0)
    if magic != b"glTF" or version != 2 or declared != len(data):
        raise ValueError(f"{path.name}: invalid GLB v2 header/length")
    json_length, json_type = struct.unpack_from("<II", data, 12)
    if json_type != 0x4E4F534A or 20 + json_length > len(data):
        raise ValueError(f"{path.name}: invalid JSON chunk")
    doc = json.loads(data[20:20 + json_length].decode("utf-8").rstrip(" \t\r\n\0"))
    if doc.get("asset", {}).get("version") != "2.0":
        raise ValueError(f"{path.name}: asset.version is not 2.0")
    return {
        "path": path.name,
        "bytes": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "nodes": len(doc.get("nodes", [])),
        "meshes": len(doc.get("meshes", [])),
        "extensions_used": doc.get("extensionsUsed", []),
    }


def norm_name(value: str) -> str:
    value = value.lower().strip()
    value = value.replace("_", " ")
    value = value.replace("(", " ").replace(")", " ")
    value = " ".join(value.split())
    for side in ("left ", "right "):
        if value.startswith(side):
            value = value[len(side):]
            break
    return value


def classify_bodyexplorer_row(row: dict) -> str:
    name = row.get("name", "").lower()
    if row.get("isTendon") or any(token in name for token in (
        "ligament", "retinaculum", "membrane", "fascia", "aponeurosis",
        "tendon", "tendinous arch", "tract"
    )):
        return "connective"
    if "cartilage" in name:
        return "cartilage"
    return "muscle"


def mesh_objects():
    return [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def import_glb(path: Path):
    reset_scene()
    bpy.ops.import_scene.gltf(filepath=str(path))
    return mesh_objects()


def world_bounds(objects):
    mins = Vector((float("inf"), float("inf"), float("inf")))
    maxs = Vector((float("-inf"), float("-inf"), float("-inf")))
    for obj in objects:
        matrix = obj.matrix_world
        for vertex in obj.data.vertices:
            p = matrix @ vertex.co
            for axis in range(3):
                mins[axis] = min(mins[axis], p[axis])
                maxs[axis] = max(maxs[axis], p[axis])
    if not objects or any(not math.isfinite(v) for v in (*mins, *maxs)):
        raise RuntimeError("Could not calculate anatomy source bounds")
    return mins, maxs, (mins + maxs) * 0.5


def bake_world_and_scale(obj, factor: float):
    obj.data = obj.data.copy()
    obj.data.transform(obj.matrix_world)
    obj.matrix_world = Matrix.Identity(4)
    for vertex in obj.data.vertices:
        vertex.co *= factor


def transform_bodyexplorer_bp3d(obj, center: Vector):
    """Match BodyExplorer's published BP3D -> scene axes, with mm -> UE cm."""
    obj.data = obj.data.copy()
    obj.data.transform(obj.matrix_world)
    obj.matrix_world = Matrix.Identity(4)
    for vertex in obj.data.vertices:
        x, y, z = vertex.co
        vertex.co = Vector(((x - center.x) * 0.1,
                            (z - center.z) * 0.1,
                            -(y - center.y) * 0.1))


def export_selected(path: Path, objects):
    objects = list(objects)
    if not objects:
        raise RuntimeError(f"No meshes selected for {path.name}")
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    path.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.fbx(
        filepath=str(path),
        use_selection=True,
        object_types={"MESH"},
        use_mesh_modifiers=False,
        add_leaf_bones=False,
        bake_anim=False,
        apply_scale_options="FBX_SCALE_ALL",
        axis_forward="-Z",
        axis_up="Y",
        path_mode="COPY",
        embed_textures=True,
        use_custom_props=True,
    )
    if not path.is_file() or path.stat().st_size == 0:
        raise RuntimeError(f"FBX export failed: {path.name}")
    return {"path": path.name, "bytes": path.stat().st_size,
            "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
            "mesh_objects": len(objects)}


def attach_source_metadata(obj, row, source_id):
    obj["source_id"] = source_id
    obj["reference_only"] = True
    if row.get("fmaId"):
        obj["fma_id"] = row["fmaId"]
    if row.get("bpId"):
        obj["bp_id"] = row["bpId"]
    if row.get("source"):
        obj["source_dataset"] = row["source"]
    if "isTendon" in row:
        obj["connective_tissue_flag"] = bool(row["isTendon"])


def bodyexplorer_gap_import(args, ecorche, report, inventory, skeleton_inventory):
    ecorche_fma = {x.get("fma") for x in ecorche if x.get("fma")}
    ecorche_names = {norm_name(x.get("name", "")) for x in ecorche}
    mapping = read_json(args.bodyexplorer_mapping)
    bones = read_json(args.bodyexplorer_bones)

    missing_fma_rows = [
        row for row in mapping
        if row.get("fmaId") and row["fmaId"] not in ecorche_fma
    ]
    missing_name_rows = [
        row for row in mapping
        if not row.get("fmaId") and norm_name(row.get("name", "")) not in ecorche_names
    ]
    missing_rows = missing_fma_rows + missing_name_rows
    if len(missing_rows) != 110:
        raise RuntimeError(f"Expected 110 missing BodyExplorer mesh records, got {len(missing_rows)}")
    missing_fma_ids = {row["fmaId"] for row in missing_fma_rows}
    if len(missing_fma_ids) != EXPECTED["bodyexplorer_missing_fma_ids"]:
        raise RuntimeError(f"Expected 93 missing BodyExplorer FMA IDs, got {len(missing_fma_ids)}")
    inventory_fma_ids = {row["fma_id"] for row in inventory["bodyexplorer"]["missing_structures"]}
    if missing_fma_ids != inventory_fma_ids:
        raise RuntimeError("Computed BodyExplorer FMA gap does not match the committed anatomy gap inventory")
    if len(missing_fma_rows) != EXPECTED["bodyexplorer_missing_fma_records"]:
        raise RuntimeError(f"Expected 106 missing FMA mesh records, got {len(missing_fma_rows)}")
    if len(missing_name_rows) != EXPECTED["bodyexplorer_missing_name_only_records"]:
        raise RuntimeError(f"Expected 4 name-only structures, got {len(missing_name_rows)}")
    inventory_name_only = {row["mesh_node"] for row in inventory["bodyexplorer"]["missing_name_only_structures"]}
    if {row["name"] for row in missing_name_rows} != inventory_name_only:
        raise RuntimeError("Computed no-FMA fascia gap does not match the committed anatomy gap inventory")
    unique_missing_fma = {}
    for row in missing_fma_rows:
        unique_missing_fma.setdefault(row["fmaId"], row)
    category_counts = dict(collections.Counter(
        classify_bodyexplorer_row(row) for row in unique_missing_fma.values()
    ))
    expected_categories = {"muscle": 81, "connective": 10, "cartilage": 2}
    if category_counts != expected_categories:
        raise RuntimeError(f"BodyExplorer anatomy category mismatch: {category_counts}")
    if any(classify_bodyexplorer_row(row) != "connective" for row in missing_name_rows):
        raise RuntimeError("The four no-FMA missing structures are expected to be fascia/connective tissue")

    anatomy_objects = import_glb(args.bodyexplorer_anatomy)
    if len(anatomy_objects) != EXPECTED["bodyexplorer_anatomy_meshes"]:
        raise RuntimeError(f"Expected 467 BodyExplorer anatomy meshes, got {len(anatomy_objects)}")
    source_min, source_max, center = world_bounds(anatomy_objects)
    object_by_name = {obj.name: obj for obj in anatomy_objects}
    mapping_names = {row["name"] for row in mapping}
    if mapping_names != set(object_by_name):
        raise RuntimeError("BodyExplorer anatomy node names do not exactly match its 467-entry mesh mapping")
    expected_names = {row["name"] for row in missing_rows}
    absent = sorted(expected_names - set(object_by_name))
    if absent:
        raise RuntimeError("BodyExplorer GLB is missing mapped nodes: " + ", ".join(absent[:20]))

    selected = []
    for row in missing_rows:
        obj = object_by_name[row["name"]]
        transform_bodyexplorer_bp3d(obj, center)
        attach_source_metadata(obj, row, "bodyexplorer")
        selected.append(obj)
    report["bodyexplorer"]["missing_structure_objects"] = export_selected(
        args.output_dir / "bodyexplorer-alternative-missing-structures.fbx", selected
    )
    report["bodyexplorer"]["missing_fma_ids"] = sorted(missing_fma_ids)
    report["bodyexplorer"]["missing_unique_fma_counts_by_category"] = category_counts
    report["bodyexplorer"]["missing_name_only_connective_meshes"] = len(missing_name_rows)
    report["bodyexplorer"]["missing_structures"] = [
        {"name": row["name"], "fma_id": row.get("fmaId") or None,
         "bp_id": row.get("bpId") or None, "source": row.get("source"),
         "is_tendon": bool(row.get("isTendon")), "category": classify_bodyexplorer_row(row)}
        for row in missing_rows
    ]

    ecorche_bone_fma = {x.get("fma") for x in ecorche
                        if x.get("fma") and x.get("tissue") == "bone"}
    name_occurrences = collections.Counter()
    for row in bones:
        name_occurrences[row["name"]] += 1
        occurrence = name_occurrences[row["name"]]
        row["glb_node_name"] = row["name"] if occurrence == 1 else f'{row["name"]} ({occurrence})'
    missing_bone_rows = [row for row in bones if row.get("fma_id") not in ecorche_bone_fma]
    missing_bone_ids = {row["fma_id"] for row in missing_bone_rows if row.get("fma_id")}
    if len(missing_bone_ids) != EXPECTED["bodyexplorer_missing_bones"]:
        raise RuntimeError(f"Expected 3 missing bone FMA IDs, got {len(missing_bone_ids)}")
    inventory_bone_ids = {row["fma_id"] for row in inventory["bodyexplorer"]["bone_comparison"]["bodyexplorer_only"]}
    if missing_bone_ids != inventory_bone_ids:
        raise RuntimeError("Computed missing bone FMA IDs do not match the committed anatomy gap inventory")
    if len(missing_bone_rows) != EXPECTED["bodyexplorer_missing_bone_mesh_records"]:
        raise RuntimeError(f"Expected 6 missing bone mesh records, got {len(missing_bone_rows)}")
    inventory_bone_nodes = {
        mesh["glb_node"]
        for row in inventory["bodyexplorer"]["bone_comparison"]["bodyexplorer_only"]
        for mesh in row["mesh_records"]
    }
    if {row["glb_node_name"] for row in missing_bone_rows} != inventory_bone_nodes:
        raise RuntimeError("Computed missing bone mesh nodes do not match the committed anatomy gap inventory")

    standard_206_fma = {row["fma_id"] for row in skeleton_inventory["bones"]}
    covered_by_206_rows = [row for row in missing_bone_rows if row["fma_id"] in standard_206_fma]
    optional_bone_rows = [row for row in missing_bone_rows if row["fma_id"] not in standard_206_fma]
    optional_bone_ids = {row["fma_id"] for row in optional_bone_rows}
    inventory_optional = inventory["bodyexplorer"]["bone_comparison"]["optional_variants"]
    inventory_optional_ids = {row["fma_id"] for row in inventory_optional}
    inventory_optional_nodes = {
        mesh["glb_node"] for row in inventory_optional for mesh in row["mesh_records"]
    }
    if optional_bone_ids != inventory_optional_ids or len(optional_bone_ids) != EXPECTED["bodyexplorer_optional_bone_fma"]:
        raise RuntimeError("BodyExplorer optional sesamoid FMA IDs do not match the committed anatomy inventory")
    if len(optional_bone_rows) != EXPECTED["bodyexplorer_optional_bone_mesh_records"]:
        raise RuntimeError("Expected four optional foot sesamoid mesh fragments")
    if {row["glb_node_name"] for row in optional_bone_rows} != inventory_optional_nodes:
        raise RuntimeError("Optional sesamoid source mesh nodes do not match the committed anatomy inventory")
    if not any(row["fma_id"] == "FMA52749" for row in covered_by_206_rows):
        raise RuntimeError("BodyExplorer hyoid must be recognized as covered by the canonical 206-bone Z-Anatomy inventory")

    skeleton_objects = import_glb(args.bodyexplorer_skeleton)
    if len(skeleton_objects) != EXPECTED["bodyexplorer_bone_meshes"]:
        raise RuntimeError(f"Expected 201 BodyExplorer bone meshes, got {len(skeleton_objects)}")
    skeleton_by_name = {obj.name: obj for obj in skeleton_objects}
    expected_skeleton_names = {row["glb_node_name"] for row in bones}
    if expected_skeleton_names != set(skeleton_by_name):
        raise RuntimeError("BodyExplorer skeleton node names do not exactly match its 201-entry bone mapping")
    absent_bones = sorted({row["glb_node_name"] for row in missing_bone_rows} - set(skeleton_by_name))
    if absent_bones:
        raise RuntimeError("BodyExplorer skeleton GLB is missing mapped bones: " + ", ".join(absent_bones))
    selected_bones = []
    for row in optional_bone_rows:
        obj = skeleton_by_name[row["glb_node_name"]]
        transform_bodyexplorer_bp3d(obj, center)
        obj["source_id"] = "bodyexplorer"
        obj["fma_id"] = row["fma_id"]
        obj["bp_id"] = row.get("bp_id", "")
        obj["source_node_name"] = row["glb_node_name"]
        obj["reference_only"] = True
        selected_bones.append(obj)
    report["bodyexplorer"]["covered_by_standard_206_inventory"] = covered_by_206_rows
    report["bodyexplorer"]["optional_variant_bones"] = optional_bone_rows
    report["bodyexplorer"]["optional_variant_bone_objects"] = export_selected(
        args.output_dir / "bodyexplorer-optional-sesamoid-variants.fbx", selected_bones
    )
    report["bodyexplorer"]["all_fma_missing_bones_vs_ecorche"] = missing_bone_rows
    report["bodyexplorer"]["source_bounds_mm"] = {
        "min": list(source_min),
        "max": list(source_max),
        "center": list(center),
    }


def human_muscle_rig_gap_import(args, ecorche, bodyexplorer_mapping, report, inventory):
    metadata = read_json(args.human_muscle_rig_metadata)
    structures = metadata.get("structures", [])
    if len(structures) != EXPECTED["human_muscle_rig_structures"]:
        raise RuntimeError(f"Expected 261 Human Muscle Rig structures, got {len(structures)}")
    if len(metadata.get("joints", [])) != EXPECTED["human_muscle_rig_joints"]:
        raise RuntimeError("Human Muscle Rig 76-joint source contract mismatch")
    expected_connective_bases = {row["id"] for row in inventory["human_muscle_rig"]["connective_base_structures"]}
    actual_connective_bases = {row.get("base") for row in structures if row.get("layer") == "connective"}
    if not expected_connective_bases.issubset(actual_connective_bases):
        raise RuntimeError("Human Muscle Rig connective layer does not match the pinned 8-structure source catalog")

    ecorche_fma = {x.get("fma") for x in ecorche if x.get("fma")}
    bodyexplorer_fma = {x.get("fmaId") for x in bodyexplorer_mapping if x.get("fmaId")}
    ecorche_names = {norm_name(x.get("name", "")) for x in ecorche}
    bodyexplorer_names = {norm_name(x.get("name", "")) for x in bodyexplorer_mapping}
    missing = []
    for row in structures:
        if row.get("layer") != "connective":
            continue
        fmas = [x for x in row.get("fma", []) if x]
        covered = (all(f in ecorche_fma or f in bodyexplorer_fma for f in fmas)
                   if fmas else
                   norm_name(row.get("names", {}).get("en", row.get("id", "")))
                   in (ecorche_names | bodyexplorer_names))
        if not covered:
            missing.append(row)
    if not missing:
        raise RuntimeError("No missing Human Muscle Rig connective structures found")
    missing_cells = {int(row["cell"]): row for row in missing}

    objects = import_glb(args.human_muscle_rig)
    if not objects:
        raise RuntimeError("Human Muscle Rig GLB imported no meshes")
    connective_slot_indices = set()
    for obj in objects:
        for index, slot in enumerate(obj.material_slots):
            name = (slot.name or (slot.material.name if slot.material else "")).lower()
            if "connective" in name:
                connective_slot_indices.add((obj.name, index))
    if not connective_slot_indices:
        raise RuntimeError("Human Muscle Rig GLB has no connective material slot")

    extracted = []
    extracted_cells = set()
    cells_total = int(metadata.get("palette", {}).get("cells", 512))
    for obj in objects:
        slots = {idx for obj_name, idx in connective_slot_indices if obj_name == obj.name}
        if not slots:
            continue
        obj.data = obj.data.copy()
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        for modifier in [m for m in obj.modifiers if m.type == "ARMATURE"]:
            bpy.ops.object.modifier_apply(modifier=modifier.name)
        obj.data.transform(obj.matrix_world)
        obj.matrix_world = Matrix.Identity(4)
        uv_layer = obj.data.uv_layers.active
        if uv_layer is None:
            raise RuntimeError("Human Muscle Rig connective mesh has no UV palette coordinates")
        faces_by_cell = collections.defaultdict(list)
        for polygon in obj.data.polygons:
            if polygon.material_index not in slots:
                continue
            u = sum(uv_layer.data[i].uv.x for i in polygon.loop_indices) / len(polygon.loop_indices)
            cell = int(math.floor(u * cells_total + 1e-6))
            if cell in missing_cells:
                faces_by_cell[cell].append(polygon)

        for cell, polygons in faces_by_cell.items():
            row = missing_cells[cell]
            used_vertices = sorted({vertex for poly in polygons for vertex in poly.vertices})
            vertex_remap = {old: new for new, old in enumerate(used_vertices)}
            faces = [[vertex_remap[v] for v in poly.vertices] for poly in polygons]
            new_mesh = bpy.data.meshes.new("HMR_" + row["id"])
            new_mesh.from_pydata([obj.data.vertices[i].co[:] for i in used_vertices], [], faces)
            new_mesh.update()
            new_uv = new_mesh.uv_layers.new(name="UVMap")
            for new_poly, old_poly in zip(new_mesh.polygons, polygons):
                for new_loop, old_loop in zip(new_poly.loop_indices, old_poly.loop_indices):
                    new_uv.data[new_loop].uv = uv_layer.data[old_loop].uv
            source_material = obj.material_slots[next(iter(slots))].material
            if source_material:
                new_mesh.materials.append(source_material)
            new_obj = bpy.data.objects.new("HMR_" + row["id"] + "_" + row.get("side", "midline"), new_mesh)
            bpy.context.scene.collection.objects.link(new_obj)
            for vertex in new_obj.data.vertices:
                vertex.co *= 100.0  # donor metres -> Unreal centimetres
            new_obj["source_id"] = "human_muscle_rig"
            new_obj["structure_id"] = row["id"]
            new_obj["structure_name"] = row.get("names", {}).get("en", row["id"])
            new_obj["source_cell"] = cell
            new_obj["reference_only"] = True
            extracted.append(new_obj)
            extracted_cells.add(cell)

    missing_cells_without_geometry = sorted(set(missing_cells) - extracted_cells)
    if missing_cells_without_geometry:
        raise RuntimeError(f"Human Muscle Rig connective cells have no extracted geometry: {missing_cells_without_geometry}")
    if not extracted:
        raise RuntimeError("No missing Human Muscle Rig connective geometry extracted")
    report["human_muscle_rig"]["missing_connective_structures"] = [
        {"id": row["id"], "name": row.get("names", {}).get("en", row["id"]),
         "cell": row["cell"], "side": row.get("side"), "fma": row.get("fma", [])}
        for row in missing
    ]
    report["human_muscle_rig"]["connective_reference"] = export_selected(
        args.output_dir / "human-muscle-rig-alternative-connective.fbx", extracted
    )


def open_anatomy_female_import(args, report, source_map):
    catalog = read_json(args.open_anatomy_catalog)
    if len(source_map.get("mappings", [])) != 29:
        raise RuntimeError("Female anatomy geometry source map must cover all 29 registry entries")
    if len(catalog) != EXPECTED["open_anatomy_catalog_entries"]:
        raise RuntimeError(f"Expected 147 Open Anatomy catalog entries, got {len(catalog)}")
    counts = dict(collections.Counter(row.get("system", "unknown") for row in catalog))
    expected_system_counts = {"joints": 12, "muscles": 41, "nerves": 2, "organs": 41, "skeleton": 28, "skin": 1, "vessels": 22}
    if counts != expected_system_counts:
        raise RuntimeError(f"Open Anatomy female catalog system counts mismatch: {counts}")
    objects = import_glb(args.open_anatomy_female)
    if len(objects) != EXPECTED["open_anatomy_female_meshes"]:
        raise RuntimeError(f"Expected 133 female anatomy mesh objects, got {len(objects)}")
    names = {obj.name for obj in objects}
    mapped_nodes = set(source_map.get("imported_reference_nodes", []))
    if mapped_nodes != FEMALE_NODE_REQUIREMENTS:
        raise RuntimeError("Female anatomy source map node requirements do not match the importer contract")
    missing_nodes = sorted(mapped_nodes - names)
    if missing_nodes:
        raise RuntimeError("Female anatomy model missing required nodes: " + ", ".join(missing_nodes))
    for obj in objects:
        bake_world_and_scale(obj, 100.0)  # source metres -> Unreal centimetres
        obj["source_id"] = "open_anatomy_3d_female"
        obj["reference_only"] = True
        obj["source_commit"] = "c050aa7b1bc56ceed668199b01ea017341928d7b"
    report["open_anatomy_female"] = {
        "catalog_entries": len(catalog),
        "whole_body_skin_mesh_present": "skin" in names,
        "system_counts": counts,
        "mesh_objects": len(objects),
        "female_specific_nodes": sorted(FEMALE_NODE_REQUIREMENTS),
        "note": "The catalog is shared across sex variants; only geometry nodes actually present in anatomy-female.glb were imported. Male reproductive entries in the shared catalog are not present in this female GLB.",
        "fbx": export_selected(args.output_dir / "open-anatomy-female-reference.fbx", objects),
    }


def main():
    args = parse_args()
    args.output_dir.mkdir(parents=True, exist_ok=True)
    ecorche = read_json(args.ecorche_catalog)
    inventory = read_json(args.gap_inventory)
    skeleton_inventory = read_json(args.skeleton_inventory)
    female_source_map = read_json(args.female_source_map)
    if len(ecorche) != 634:
        raise RuntimeError(f"Expected 634 Écorché catalog entries, got {len(ecorche)}")

    report = {
        "status": "BLENDER_REFERENCE_IMPORTS_PASSED",
        "baseline": {"source": "Charleeh/ecorche", "catalog_entries": len(ecorche)},
        "bodyexplorer": {},
        "human_muscle_rig": {},
        "open_anatomy_female": {},
        "integration_boundary": {
            "MHR_126_modified": False,
            "skin_weights_transferred": False,
            "donor_skeleton_attached": False,
            "runtime_deformation_enabled": False,
            "all_outputs_are_static_reference_meshes": True,
        },
        "source_glbs": [
            validate_glb(args.bodyexplorer_anatomy),
            validate_glb(args.bodyexplorer_skeleton),
            validate_glb(args.human_muscle_rig),
            validate_glb(args.open_anatomy_female),
        ],
    }

    mapping = read_json(args.bodyexplorer_mapping)
    bones = read_json(args.bodyexplorer_bones)
    report["bodyexplorer"]["mapping_entries"] = len(mapping)
    report["bodyexplorer"]["bone_records"] = len(bones)
    if len(mapping) != 467 or len(bones) != 201:
        raise RuntimeError("Pinned BodyExplorer mapping/bone inventory size mismatch")

    bodyexplorer_gap_import(args, ecorche, report, inventory, skeleton_inventory)
    human_muscle_rig_gap_import(args, ecorche, mapping, report, inventory)
    open_anatomy_female_import(args, report, female_source_map)

    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main()
