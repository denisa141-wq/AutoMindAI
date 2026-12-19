"""Pure-Python acceptance rules for a read-only audit of the existing AutoMindAI avatar scene."""
from __future__ import annotations

from typing import Any

EXPECTED_BONE_COUNT = 126
WEIGHT_SUM_TOLERANCE = 1.0e-3


def validate_scene_report(
    report: Any, rig_manifest: Any, expression_map: Any,
    expression_catalog: Any = None,
) -> tuple[list[str], list[str]]:
    errors: list[str] = []
    warnings: list[str] = []

    if not isinstance(report, dict):
        return ["scene report must be a JSON object"], []
    if not isinstance(rig_manifest, dict):
        return ["avatar rig manifest must be a JSON object"], []
    if not isinstance(expression_map, dict):
        return ["expression map must be a JSON object"], []

    required_joints = rig_manifest.get("required_joints")
    required_joints_valid = (
        isinstance(required_joints, list)
        and all(isinstance(name, str) and name for name in required_joints)
    )
    if (
        not required_joints_valid
        or len(required_joints) != EXPECTED_BONE_COUNT
        or len(set(required_joints)) != EXPECTED_BONE_COUNT
    ):
        errors.append("avatar rig manifest must declare 126 unique required joints")

    if report.get("armature_count") != 1:
        errors.append("scene must contain exactly one armature")
    if report.get("bone_count") != EXPECTED_BONE_COUNT:
        errors.append("authoritative armature must contain exactly 126 bones")

    bone_names = report.get("bone_names")
    if not isinstance(bone_names, list):
        bone_names = []
        errors.append("bone_names must be a list")
    bone_names_valid = all(isinstance(name, str) and name for name in bone_names)
    if (
        not bone_names_valid
        or len(bone_names) != EXPECTED_BONE_COUNT
        or len(set(bone_names)) != len(bone_names)
    ):
        errors.append("scene bone names must contain 126 unique entries")

    if required_joints_valid and bone_names_valid:
        missing = sorted(set(required_joints) - set(bone_names))
        if missing:
            errors.append(f"scene is missing required native joints: {missing[:12]}")

    roots = report.get("root_bones")
    if not isinstance(roots, list) or len(roots) != 1:
        errors.append("native rig must have exactly one root bone")
    if report.get("jaw_parent") != "c_head":
        errors.append("native c_jaw parent must remain c_head")

    if not isinstance(report.get("mesh_count"), int) or report["mesh_count"] < 1:
        errors.append("scene must contain at least one mesh")
    if not isinstance(report.get("skinned_mesh_count"), int) or report["skinned_mesh_count"] < 1:
        errors.append("scene must contain at least one mesh bound to the native armature")

    for key in ("unweighted_vertices", "invalid_weight_values", "dangling_vertex_groups", "unbound_weighted_mesh_count"):
        value = report.get(key)
        if not isinstance(value, int) or value < 0:
            errors.append(f"{key} must be a non-negative integer")
        elif value:
            errors.append(f"{key} must be zero, got {value}")

    non_normalized = report.get("non_normalized_vertices")
    if not isinstance(non_normalized, int) or non_normalized < 0:
        errors.append("non_normalized_vertices must be a non-negative integer")
    elif non_normalized:
        warnings.append(
            f"{non_normalized} vertices have weight sums outside "
            f"{WEIGHT_SUM_TOLERANCE:g} tolerance"
        )

    if report.get("source_asset_mutation") != "none":
        errors.append("audit must not modify source avatar assets")
    if report.get("scene_saved") is not False:
        errors.append("read-only audit must not save the opened Blender scene")

    shape_names = report.get("shape_key_names")
    if not isinstance(shape_names, list) or not all(isinstance(name, str) for name in shape_names):
        shape_names = []
        warnings.append("shape_key_names unavailable; facial coverage is NOT MEASURED")

    channels = expression_map.get("channels")
    if not isinstance(channels, dict):
        errors.append("expression map channels must be an object")
        channels = {}

    expected_shapes: set[str] = set()
    if expression_catalog is not None:
        catalog_rows = expression_catalog.get("channels") if isinstance(expression_catalog, dict) else None
        if not isinstance(catalog_rows, list):
            errors.append("MHR expression catalog channels must be a list")
            catalog_rows = []
        shape_by_coefficient = {
            row.get("coefficient_index"): row.get("shape_key")
            for row in catalog_rows
            if isinstance(row, dict)
            and type(row.get("coefficient_index")) is int
            and isinstance(row.get("shape_key"), str)
        }
        for channel in channels.values():
            if not isinstance(channel, dict):
                continue
            indices = channel.get("indices", [])
            if not isinstance(indices, list):
                errors.append("expression-map indices must be lists")
                continue
            for index in indices:
                if type(index) is not int or index not in shape_by_coefficient:
                    errors.append(f"expression-map coefficient index is absent from MHR catalog: {index}")
                else:
                    expected_shapes.add(shape_by_coefficient[index])
    else:
        for channel in channels.values():
            if isinstance(channel, dict):
                names = channel.get("mhr", [])
                if isinstance(names, list):
                    expected_shapes.update(name for name in names if isinstance(name, str))

    missing_shapes = sorted(expected_shapes - set(shape_names))
    if not expected_shapes:
        warnings.append("no mapped facial expression shapes available; facial coverage is NOT MEASURED")
    elif missing_shapes:
        warnings.append(
            f"{len(missing_shapes)} mapped facial expression shapes are absent: "
            f"{missing_shapes[:12]}"
        )

    muscle = rig_manifest.get("muscle_system", {})
    connective = rig_manifest.get("connective_tissue_system", {})
    if isinstance(muscle, dict) and muscle.get("deformation") != "enabled":
        warnings.append("production muscle deformation is not declared enabled")
    if isinstance(connective, dict) and connective.get("deformation") != "enabled":
        warnings.append("production tendon/ligament deformation is not declared enabled")

    return errors, warnings
