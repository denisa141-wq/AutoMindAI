#!/usr/bin/env python3
"""Unified, non-destructive TMJ source audit and candidate-region atlas.

No registration, repair, scaling, rotation, remeshing, or source modification.
Candidate ROIs are coordinate navigation aids, not approved anatomical landmarks.
MHR-126 and Skin Weights are outside this tool's write scope.
"""
from __future__ import annotations
import argparse
import hashlib
import json
from pathlib import Path
import numpy as np
import trimesh


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


# These ROI coordinates were derived only for the exact local source pair below.
# A different input pair must not inherit these coordinates silently.
ROI_REFERENCE_SHA256 = {
    "paired_glb": "223d386586b58298d642e055e550d268dd262ddc165415b1508375ca7a66d272",
    "mandible_stl": "97288a0372c82f3d88e417a31dbdf998265ca838924d7b5683e19bd7858e3bc4",
}


def roi_reference_matches(glb_path: Path, stl_path: Path) -> bool:
    return (
        sha256(glb_path) == ROI_REFERENCE_SHA256["paired_glb"]
        and sha256(stl_path) == ROI_REFERENCE_SHA256["mandible_stl"]
    )


def summarize(mesh) -> dict:
    return {
        "vertices": int(len(mesh.vertices)),
        "faces": int(len(mesh.faces)),
        "bounds_min_raw": mesh.bounds[0].tolist(),
        "bounds_max_raw": mesh.bounds[1].tolist(),
        "extents_raw": mesh.extents.tolist(),
        "watertight": bool(mesh.is_watertight),
        "winding_consistent": bool(mesh.is_winding_consistent),
    }


def load_inputs(glb_path: Path, stl_path: Path):
    scene = trimesh.load(glb_path, force="scene", process=False)
    required = {"SKULL_CRANIAL_MAXILLA", "SKULL_MANDIBLE"}
    missing = required.difference(scene.geometry.keys())
    if missing:
        raise ValueError(f"GLB missing required geometries: {sorted(missing)}")
    skull = scene.geometry["SKULL_CRANIAL_MAXILLA"]
    jaw = scene.geometry["SKULL_MANDIBLE"]
    stl = trimesh.load(stl_path, force="mesh", process=False)
    arrays_match = (
        jaw.vertices.shape == stl.vertices.shape
        and jaw.faces.shape == stl.faces.shape
        and np.array_equal(jaw.vertices, stl.vertices)
        and np.array_equal(jaw.faces, stl.faces)
    )
    transforms = {}
    for node in scene.graph.nodes_geometry:
        matrix, _ = scene.graph[node]
        transforms[node] = np.asarray(matrix, dtype=float)
    identity = np.eye(4)
    identity_nodes = all(
        node in transforms and np.allclose(transforms[node], identity, atol=1e-12)
        for node in ("SKULL_CRANIAL_MAXILLA", "SKULL_MANDIBLE")
    )
    return skull, jaw, arrays_match, identity_nodes, transforms


def create_atlas(skull, jaw, output_path: Path) -> dict:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    candidates = {
        "XMIN_coordinate_roi": [186.41486156348026, 211.740366155451, 1596.4824399081144],
        "XMAX_coordinate_roi": [290.4741590520097, 215.4479470404635, 1595.2624214091486],
    }
    fig, axes = plt.subplots(2, 2, figsize=(14, 10))
    regions = {}
    for col, (name, center) in enumerate(candidates.items()):
        c = np.asarray(center, dtype=float)
        per_mesh = {}
        for mesh, mesh_name, color in (
            (jaw, "mandible", "#1769aa"),
            (skull, "cranium_maxilla", "#d97706"),
        ):
            points = np.asarray(mesh.vertices)
            mask = (
                (np.linalg.norm(points[:, :2] - c[:2], axis=1) < 17.0)
                & (np.abs(points[:, 2] - c[2]) < 20.0)
            )
            selected = points[mask]
            count = len(selected)
            if count > 15000:
                selected = selected[np.linspace(0, count - 1, 15000).astype(int)]
            axes[0, col].scatter(selected[:, 0], selected[:, 2], s=1, c=color, alpha=.5, label=mesh_name)
            axes[1, col].scatter(selected[:, 1], selected[:, 2], s=1, c=color, alpha=.5, label=mesh_name)
            per_mesh[mesh_name] = {"roi_vertex_count": int(count), "plot_sample_count": int(len(selected))}
        axes[0, col].set_title(f"{name}: X-Z raw projection")
        axes[1, col].set_title(f"{name}: Y-Z raw projection")
        for ax in (axes[0, col], axes[1, col]):
            ax.legend(markerscale=5)
            ax.grid(True, alpha=.2)
            ax.set_aspect("equal", adjustable="datalim")
        axes[0, col].set_xlabel("X raw")
        axes[0, col].set_ylabel("Z raw")
        axes[1, col].set_xlabel("Y raw")
        axes[1, col].set_ylabel("Z raw")
        regions[name] = {
            "center_raw": center,
            "roi_xy_radius_raw": 17.0,
            "roi_z_half_range_raw": 20.0,
            "meshes": per_mesh,
        }
    fig.suptitle("AutoMindAI TMJ candidate regions — raw coordinates only; not anatomical segmentation")
    fig.tight_layout()
    output_path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(output_path, dpi=180)
    plt.close(fig)
    return regions


def main() -> int:
    root = Path(__file__).resolve().parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pair-glb", type=Path, default=root / "inputs" / "AutoMindAI_user_skull_pair_unregistered.glb")
    parser.add_argument("--jaw-stl", type=Path, default=root / "inputs" / "SKULL_MANDIBLE.stl")
    parser.add_argument("--output-dir", type=Path, default=root / "output")
    args = parser.parse_args()
    for source in (args.pair_glb, args.jaw_stl):
        if not source.is_file():
            parser.error(f"required input not found: {source}. Put source files in the local inputs folder or pass explicit paths; source meshes are intentionally not committed to Git.")
    args.output_dir.mkdir(parents=True, exist_ok=True)
    skull, jaw, arrays_match, identity_nodes, transforms = load_inputs(args.pair_glb, args.jaw_stl)

    glb_hash, stl_hash = sha256(args.pair_glb), sha256(args.jaw_stl)
    roi_reference_ok = roi_reference_matches(args.pair_glb, args.jaw_stl)

    coordinate = {
        "artifact": "AutoMindAI_TMJ_coordinate_frame_audit",
        "status": "RAW_COORDINATE_AUDIT_ONLY_ANATOMICAL_FRAME_UNVERIFIED",
        "sources": {"paired_glb_sha256": glb_hash, "mandible_stl_sha256": stl_hash},
        "candidate_roi_reference_compatible": roi_reference_ok,
        "mesh_summaries": {"cranium_maxilla": summarize(skull), "mandible": summarize(jaw)},
        "transform_audit": {
            "node_world_transforms": {k: v.tolist() for k, v in transforms.items()},
            "all_identity": identity_nodes,
            "jaw_geometry_arrays_exactly_match_separate_stl": arrays_match,
        },
        "coordinate_frame_decision": {
            "units": "UNKNOWN", "axis_convention": "UNKNOWN", "handedness": "UNKNOWN",
            "anatomical_left_right": "UNKNOWN", "common_frame_proven": False,
            "pca_axes_are_anatomical": False, "transforms_applied": False,
            "source_geometry_modified": False,
            "decision": "Do not register or alter source meshes from bounds alone.",
        },
        "protected_assets": {
            "mhr_126_modified": False, "skin_weights_modified": False,
            "source_mesh_vertices_modified": False, "source_mesh_faces_modified": False,
        },
    }
    coordinate_path = args.output_dir / "AutoMindAI_TMJ_coordinate_frame_audit.json"
    coordinate_path.write_text(json.dumps(coordinate, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    atlas_path = args.output_dir / "AutoMindAI_TMJ_landmark_candidate_inspection.png"
    atlas_path_json = args.output_dir / "AutoMindAI_TMJ_landmark_candidate_inspection.json"
    if roi_reference_ok:
        regions = create_atlas(skull, jaw, atlas_path)
        atlas = {
            "artifact": "AutoMindAI_TMJ_landmark_candidate_inspection",
            "status": "VISUAL_INSPECTION_ATLAS_GENERATED_LANDMARKS_NOT_APPROVED",
            "regions": regions,
            "image": atlas_path.name,
            "reference_pair_sha256": ROI_REFERENCE_SHA256,
            "mandible_glb_arrays_exactly_match_stl": arrays_match,
            "coordinate_policy": {
                "units": "UNKNOWN_RAW_SOURCE_UNITS", "axes_and_handedness": "UNKNOWN",
                "anatomical_left_right_inferred": False, "source_geometry_modified": False,
                "mhr_126_modified": False, "skin_weights_modified": False,
            },
            "decision": "Candidate ROIs are not validated condyles, fossae, or hinge-axis landmarks. Keep pivots and geometry unchanged.",
        }
    else:
        atlas = {
            "artifact": "AutoMindAI_TMJ_landmark_candidate_inspection",
            "status": "BLOCKED_INPUT_HASH_DOES_NOT_MATCH_ROI_REFERENCE",
            "regions": {}, "image": None,
            "expected_reference_pair_sha256": ROI_REFERENCE_SHA256,
            "actual_pair_sha256": {"paired_glb": glb_hash, "mandible_stl": stl_hash},
            "decision": "No candidate map generated: hard-coded ROI coordinates are valid only for the exact reference source pair.",
        }
    atlas_path_json.write_text(json.dumps(atlas, ensure_ascii=False, indent=2) + "\\n", encoding="utf-8")
    status = {
        "artifact": "AutoMindAI_TMJ_unified_workbench_status",
        "status": ("AUDIT_COMPLETE_ANATOMICAL_CALIBRATION_BLOCKED" if roi_reference_ok
                   else "AUDIT_COMPLETE_ATLAS_BLOCKED_REFERENCE_MISMATCH"),
        "coordinate_audit": coordinate_path.name,
        "candidate_atlas_report": atlas_path_json.name,
        "candidate_atlas_image": atlas_path.name if roi_reference_ok else None,
        "candidate_roi_reference_compatible": roi_reference_ok,
        "mandible_glb_arrays_exactly_match_stl": arrays_match,
        "glb_node_transforms_identity": identity_nodes,
        "units_axes_handedness_confirmed": False,
        "anatomical_landmarks_approved": False,
        "source_geometry_modified": False,
        "mhr_bone_count": 126,
        "mhr_modified": False,
        "skin_weights_modified": False,
        "next_required": [
            "confirm physical units and source axis/handedness metadata",
            "review original acquisition in multiplanar CBCT/DICOM views",
            "identify bilateral condylar poles and temporal articular surfaces",
            "validate neutral occlusion before defining motion paths",
        ],
    }
    status_path = args.output_dir / "AutoMindAI_TMJ_workbench_status.json"
    status_path.write_text(json.dumps(status, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"status": status["status"], "mandible_arrays_match": arrays_match,
                      "identity_node_transforms": identity_nodes,
                      "outputs": [p.name for p in (coordinate_path, atlas_path_json, status_path)] + ([atlas_path.name] if roi_reference_ok else [])},
                     ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
