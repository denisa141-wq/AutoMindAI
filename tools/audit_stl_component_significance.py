#!/usr/bin/env python3
"""Read-only STL component significance audit.

This tool does not repair, delete, merge, transform, or rewrite source meshes.
Small disconnected shells are labelled as review candidates only; they may be
intentional anatomy. Exact coordinate welding is used only in an in-memory copy.
"""
from __future__ import annotations
import argparse, csv, hashlib, io, json
from pathlib import Path
import numpy as np
import trimesh

def winding_diagnostics(mesh: trimesh.Trimesh) -> dict:
    """Count adjacent faces traversing a shared edge in the same direction."""
    inconsistent = []
    for f1, f2 in mesh.face_adjacency:
        shared = set(mesh.faces[int(f1)]) & set(mesh.faces[int(f2)])
        if len(shared) != 2:
            continue
        edge = set(shared)
        def directed_edge(face):
            for j in range(3):
                u, v = int(face[j]), int(face[(j + 1) % 3])
                if {u, v} == edge:
                    return (u, v)
            return None
        if directed_edge(mesh.faces[int(f1)]) == directed_edge(mesh.faces[int(f2)]):
            inconsistent.append((int(f1), int(f2)))
    return {
        "adjacent_face_pairs": int(len(mesh.face_adjacency)),
        "same_direction_shared_edges": len(inconsistent),
        "affected_face_indices": sorted({x for pair in inconsistent for x in pair})
    }

def inspect_stl(path: Path, relative_path: str) -> dict:
    raw = path.read_bytes()
    mesh = trimesh.load(io.BytesIO(raw), file_type="stl", force="mesh", process=False)
    if not isinstance(mesh, trimesh.Trimesh) or len(mesh.faces) == 0:
        raise ValueError(f"Invalid or empty STL: {relative_path}")
    mesh = mesh.copy()
    mesh.merge_vertices(merge_tex=True, merge_norm=True)
    comps = mesh.split(only_watertight=False)
    total_faces = max(1, len(mesh.faces))
    total_area = float(mesh.area)
    rows = []
    for i, comp in enumerate(sorted(comps, key=lambda x: len(x.faces), reverse=True)):
        face_fraction = len(comp.faces) / total_faces
        area_fraction = float(comp.area) / total_area if total_area > 0 else 0.0
        tiny = i > 0 and face_fraction < 0.001 and area_fraction < 0.001
        rows.append({
            "rank": i + 1, "faces": int(len(comp.faces)), "vertices": int(len(comp.vertices)),
            "face_fraction": round(face_fraction, 9), "area_fraction": round(area_fraction, 9),
            "watertight": bool(comp.is_watertight),
            "winding_consistent": bool(comp.is_winding_consistent),
            "signed_volume_raw": float(comp.volume),
            "bounds_raw": np.asarray(comp.bounds, dtype=float).round(6).tolist(),
            "triage": "TINY_DISCONNECTED_SHELL_CANDIDATE" if tiny else "REVIEW_IF_DISCONNECTED"
        })
    extents = (mesh.bounds[1] - mesh.bounds[0]).astype(float).tolist()
    winding = winding_diagnostics(mesh)
    return {
        "path": relative_path, "sha256": hashlib.sha256(raw).hexdigest(),
        "bytes": len(raw), "faces": int(len(mesh.faces)), "exact_unique_vertices": int(len(mesh.vertices)),
        "bounds_raw": np.asarray(mesh.bounds, dtype=float).round(6).tolist(),
        "extents_raw": np.asarray(extents, dtype=float).round(6).tolist(),
        "connected_components": len(comps), "watertight": bool(mesh.is_watertight),
        "winding_consistent": bool(mesh.is_winding_consistent),
        "signed_volume_raw": float(mesh.volume), "winding_diagnostics": winding,
        "components": rows, "automatic_repair": "PROHIBITED"
    }

def audit_tree(root: Path) -> dict:
    files = sorted(root.rglob("*.stl"))
    if not files:
        raise ValueError(f"No STL files found under {root}")
    records = [inspect_stl(p, p.relative_to(root).as_posix()) for p in files]
    return {
        "schema_version": 1, "source_root": root.name, "units": "UNCONFIRMED",
        "coordinate_frame": "UNCONFIRMED", "source_meshes_modified": False,
        "thresholds": {"tiny_component_face_fraction_below": 0.001,
                       "tiny_component_area_fraction_below": 0.001,
                       "meaning": "triage heuristic only; not permission to delete or repair"},
        "mesh_count": len(records),
        "summary": {
            "multiple_component_meshes": sum(r["connected_components"] > 1 for r in records),
            "winding_inconsistent_meshes": sum(not r["winding_consistent"] for r in records),
            "non_watertight_meshes": sum(not r["watertight"] for r in records),
            "tiny_component_candidate_count": sum(
                c["triage"] == "TINY_DISCONNECTED_SHELL_CANDIDATE"
                for r in records for c in r["components"])
        },
        "meshes": records,
        "limitations": [
            "STL has no intrinsic unit declaration; raw coordinates are not assumed to be mm.",
            "Raw coordinate axes and anatomical orientation are not inferred.",
            "A disconnected shell may be a valid anatomical sub-part.",
            "Tiny component flags are triage heuristics, not defect determinations.",
            "No registration, mirroring, smoothing, remeshing, normal flipping, or repair is performed."
        ]
    }

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("stl_root", type=Path)
    ap.add_argument("--out", type=Path, required=True)
    args = ap.parse_args()
    result = audit_tree(args.stl_root)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"mesh_count": result["mesh_count"], **result["summary"]}))
if __name__ == "__main__":
    main()
