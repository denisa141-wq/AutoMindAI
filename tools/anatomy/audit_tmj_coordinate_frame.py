#!/usr/bin/env python3
"""Non-destructive raw-coordinate audit for the supplied skull/jaw pair.

PCA is descriptive only; it is not an anatomical orientation detector.
No source mesh, transform, rig, or skin weights are modified.
"""
from __future__ import annotations
import hashlib, json
from pathlib import Path
import numpy as np
import trimesh

ROOT = Path(__file__).resolve().parents[1]
SRC, OUT = ROOT / "src", ROOT / "output"
PAIR = SRC / "AutoMindAI_user_skull_pair_unregistered.glb"
JAW_STL = SRC / "SKULL_MANDIBLE.stl"


def sha256(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def summarize(mesh):
    vertices = np.asarray(mesh.vertices, dtype=np.float64)
    sample = vertices[::max(1, len(vertices) // 100000)]
    centered = sample - sample.mean(axis=0)
    values, vectors = np.linalg.eigh(np.cov(centered.T))
    order = np.argsort(values)[::-1]
    return {
        "vertices": int(len(mesh.vertices)), "faces": int(len(mesh.faces)),
        "bounds_min": mesh.bounds[0].tolist(), "bounds_max": mesh.bounds[1].tolist(),
        "extents": mesh.extents.tolist(), "vertex_centroid": mesh.centroid.tolist(),
        "center_mass": mesh.center_mass.tolist(), "pca_sample_vertices": int(len(sample)),
        "pca_eigenvalues_descending": values[order].tolist(),
        "pca_axis_columns_unsigned_descriptive_only": vectors[:, order].tolist(),
        "winding_consistent": bool(mesh.is_winding_consistent),
        "watertight": bool(mesh.is_watertight),
    }


def main():
    scene = trimesh.load(PAIR, force="scene", process=False)
    skull, jaw = scene.geometry["SKULL_CRANIAL_MAXILLA"], scene.geometry["SKULL_MANDIBLE"]
    stl = trimesh.load(JAW_STL, process=False)
    jaw_matches_stl = (
        jaw.vertices.shape == stl.vertices.shape and jaw.faces.shape == stl.faces.shape
        and np.array_equal(jaw.vertices, stl.vertices) and np.array_equal(jaw.faces, stl.faces)
    )
    transforms = {}
    for node in scene.graph.nodes_geometry:
        matrix, name = scene.graph[node]
        transforms[name] = matrix.tolist()
    identity = np.eye(4)
    identity_nodes = all(np.allclose(transforms[n], identity, atol=1e-12)
                         for n in ("SKULL_CRANIAL_MAXILLA", "SKULL_MANDIBLE"))
    overlap_min = np.maximum(skull.bounds[0], jaw.bounds[0])
    overlap_max = np.minimum(skull.bounds[1], jaw.bounds[1])
    report = {
        "artifact": "AutoMindAI_TMJ_coordinate_frame_audit",
        "status": "RAW_COORDINATE_AUDIT_ONLY_ANATOMICAL_FRAME_UNVERIFIED",
        "sources": {
            "paired_glb_sha256": sha256(PAIR), "mandible_stl_sha256": sha256(JAW_STL)
        },
        "mesh_summaries": {"cranium_maxilla": summarize(skull), "mandible": summarize(jaw)},
        "transform_audit": {
            "node_world_transforms": transforms, "all_identity": bool(identity_nodes),
            "jaw_geometry_arrays_exactly_match_separate_stl": bool(jaw_matches_stl)
        },
        "pair_bounds": {
            "intersection_min": overlap_min.tolist(), "intersection_max": overlap_max.tolist(),
            "intersection_extent": np.maximum(0.0, overlap_max-overlap_min).tolist(),
            "interpretation": "AABB overlap only; not proof of anatomical registration or articular contact."
        },
        "coordinate_frame_decision": {
            "raw_coordinates_preserved": True, "source_meshes_modified": False,
            "transforms_applied": False, "units": "UNKNOWN", "axis_convention": "UNKNOWN",
            "handedness": "UNKNOWN", "anatomical_left_right": "UNKNOWN",
            "anterior_posterior": "UNKNOWN", "pca_axes_are_anatomical": False,
            "common_frame_proven": False,
            "decision": "Do not register or alter source meshes from bounds/PCA alone."
        },
        "protected_assets": {
            "mhr_126_modified": False, "skin_weights_modified": False,
            "source_mesh_vertices_modified": False, "source_mesh_faces_modified": False
        }
    }
    target = OUT / "AutoMindAI_TMJ_coordinate_frame_audit.json"
    target.write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(json.dumps(report, indent=2))
    print("WROTE", target)


if __name__ == "__main__":
    main()
