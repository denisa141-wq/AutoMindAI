"""Regression tests for the MHR-to-AutoMindAI rig compatibility audit."""
import json
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from audit_mhr_rig_compatibility import audit


def write_json(path: Path, value):
    path.write_text(json.dumps(value), encoding="utf-8")


def make_inputs(tmp_path: Path, *, broken_parent=False):
    bones = ["c_head", "Neck_02"]
    parent = "missing_parent" if broken_parent else "c_head"
    hierarchy = [
        {"name": "c_head", "parent": None},
        {"name": "Neck_02", "parent": parent},
    ]
    lod_reports = []
    for lod in range(7):
        lod_reports.append({
            "lod": lod,
            "armatures": [{"bones": bones, "bone_hierarchy": hierarchy}],
            "meshes": [{
                "vertex_group_names": bones,
                "shape_keys": [],
                "vertex_weight_stats": {
                    "vertex_count": 2,
                    "unweighted_vertices": 0,
                    "non_finite_weights": 0,
                    "vertices_sum_within_1e_3": 2,
                },
            }],
        })
    summary = {"blender_version": "4.2.23", "lod_reports": lod_reports}
    manifest = {
        "required_joints": ["Head"],
        "required_nodes": ["Neck_02"],
        "required_morph_targets": [],
    }
    expression_map = {"channels": {}}
    paths = [tmp_path / name for name in ("summary.json", "manifest.json", "expressions.json")]
    for path, value in zip(paths, (summary, manifest, expression_map)):
        write_json(path, value)
    return paths


def test_accepts_consistent_seven_lod_hierarchy():
    with tempfile.TemporaryDirectory() as directory:
        summary, manifest, expressions = make_inputs(Path(directory))
        report = audit(summary, manifest, expressions)
        assert report["lod_count"] == 7
        assert report["bone_hierarchy_valid"] is True
        assert report["all_vertex_groups_reference_existing_bones"] is True
        assert report["status"] == "PASS_BODY_RIG_BASELINE"


def test_rejects_missing_parent_link():
    with tempfile.TemporaryDirectory() as directory:
        summary, manifest, expressions = make_inputs(Path(directory), broken_parent=True)
        report = audit(summary, manifest, expressions)
        assert report["bone_hierarchy_valid"] is False
        assert report["status"] == "REVIEW_REQUIRED"
        assert report["bone_hierarchy_checks"]["0"]["missing_parent_links"] == ["Neck_02"]


if __name__ == "__main__":
    test_accepts_consistent_seven_lod_hierarchy()
    test_rejects_missing_parent_link()
    print("MHR rig compatibility regression tests: PASS (2/2)")
