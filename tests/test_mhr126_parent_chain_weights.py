import importlib.util
from pathlib import Path
import pytest

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("mhr_parent_chain", ROOT / "tools/analyze_mhr126_parent_chain_weights.py")
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


def inventory():
    bones = {
        "root": {"parent": None, "use_deform": True, "influenced_vertices": 0},
        "l_uparm": {"parent": "root", "use_deform": True, "influenced_vertices": 0},
        "l_lowarm": {"parent": "l_uparm", "use_deform": True, "influenced_vertices": 0},
        "l_wrist": {"parent": "l_lowarm", "use_deform": True, "influenced_vertices": 12},
        "l_eye": {"parent": "root", "use_deform": True, "influenced_vertices": 0},
    }
    for i in range(121):
        bones[f"helper_{i:03d}"] = {"parent": None, "use_deform": False, "influenced_vertices": 0}
    return {"status": "PASS", "bone_count": 126, "source": "fixture", "bones": bones}


def test_distinguishes_unweighted_parent_with_weighted_descendants():
    result = MODULE.analyze(inventory())
    row = next(x for x in result["review"] if x["bone"] == "l_uparm")
    assert row["weighted_descendants"] == ["l_wrist"]
    assert row["structural_class"] == "ZERO_DIRECT_WEIGHT_WITH_WEIGHTED_DESCENDANTS"


def test_identifies_unweighted_leaf_without_weighted_descendants():
    result = MODULE.analyze(inventory())
    row = next(x for x in result["review"] if x["bone"] == "l_eye")
    assert row["structural_class"] == "ZERO_DIRECT_WEIGHT_NO_WEIGHTED_DESCENDANTS"


def test_rejects_missing_parent():
    data = inventory()
    data["bones"]["l_eye"]["parent"] = "missing"
    with pytest.raises(ValueError, match="Unknown parent"):
        MODULE.analyze(data)


def test_rejects_hierarchy_cycle():
    data = inventory()
    data["bones"]["root"]["parent"] = "l_wrist"
    with pytest.raises(ValueError, match="Cycle detected"):
        MODULE.analyze(data)


def test_rejects_cycle_in_non_deform_helper_chain():
    data = inventory()
    data["bones"]["helper_000"]["parent"] = "helper_001"
    data["bones"]["helper_001"]["parent"] = "helper_000"
    with pytest.raises(ValueError, match="Cycle detected"):
        MODULE.analyze(data)


def test_rejects_noncanonical_inventory():
    data = inventory()
    data["bones"].pop("helper_120")
    with pytest.raises(ValueError):
        MODULE.analyze(data)
