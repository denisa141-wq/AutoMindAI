import importlib.util
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("mhr_review", ROOT / "tools/build_mhr126_semantic_weight_review.py")
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


def inventory():
    names = {
        "l_uparm": ("l_clavicle", 0, False, 0.0),
        "r_uparm": ("r_clavicle", 0, False, 0.0),
        "l_arm_twist": ("l_uparm", 20, True, 4.0),
        "r_arm_twist": ("r_uparm", 20, True, 4.005),
    }
    bones = {}
    for name, (parent, count, group, weight) in names.items():
        bones[name] = {"parent": parent, "use_deform": True,
                       "influenced_vertices": count, "vertex_group_present": group,
                       "total_weight": weight}
    for i in range(122):
        bones[f"helper_{i:03d}"] = {"parent": None, "use_deform": False,
                                    "influenced_vertices": 0, "vertex_group_present": False,
                                    "total_weight": 0.0}
    return {"status": "PASS", "bone_count": 126, "source": "fixture",
            "bones": bones, "summary": {"vertices_without_positive_influence": 0,
            "non_finite_weights": 0, "negative_weights": 0,
            "vertex_weight_sum_min": 1.0, "vertex_weight_sum_max": 1.0}}


def test_queues_unweighted_deform_bones_without_guessing_anatomy():
    result = MODULE.build_review(inventory())
    assert result["zero_influence_deform_bones"] == 2
    assert {x["bone"] for x in result["zero_influence_review_queue"]} == {"l_uparm", "r_uparm"}
    assert all(not x["anatomical_role_inferred"] for x in result["zero_influence_review_queue"])


def test_bilateral_weight_comparison_uses_tolerance():
    result = MODULE.build_review(inventory())
    pair = next(x for x in result["bilateral_weight_review"] if x["left_bone"] == "l_arm_twist")
    assert pair["review_status"] == "COUNTS_AND_TOTALS_MATCH"


def test_rejects_noncanonical_bone_count():
    data = inventory()
    data["bones"].pop("helper_121")
    with __import__("pytest").raises(ValueError):
        MODULE.build_review(data)


def test_report_is_explicitly_read_only():
    result = MODULE.build_review(inventory())
    assert result["read_only"] is True
    assert result["source_asset_modified"] is False
    assert "inferred or generated" in result["policy"]
