import importlib.util
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location(
    "mhr_parent_chain", ROOT / "tools" / "mhr_parent_chain.py"
)
module = importlib.util.module_from_spec(spec)
assert spec.loader is not None
spec.loader.exec_module(module)


def test_skips_unmapped_twist_helper_between_semantic_parent_bones():
    aliases = {"Forearm.L": "Forearm.L", "Hand.L": "Hand.L", "l_lowarm": "Forearm.L", "l_wrist": "Hand.L"}
    target_parents = {"Hand.L": "Forearm.L", "Forearm.L": "UpperArm.L"}
    mhr_parents = {"l_wrist": "l_wrist_twist", "l_wrist_twist": "l_lowarm"}
    status, expected = module.compare_semantic_parents(
        "Forearm.L", target_parents, "l_wrist_twist", mhr_parents,
        {value: key for key, value in aliases.items()}
    )
    assert status == "MATCH"
    assert expected == "Forearm.L"


def test_skips_unmapped_neck_segment_to_nearest_semantic_parent():
    aliases = {"Neck_01": "Neck_01", "Spine_03": "Spine_03", "c_neck": "Neck_01", "c_spine3": "Spine_03"}
    target_parents = {"Head": "Neck_02", "Neck_02": "Neck_01"}
    mhr_parents = {"c_head": "c_neck", "c_neck": "c_spine3"}
    status, expected = module.compare_semantic_parents(
        "Neck_02", target_parents, "c_neck", mhr_parents,
        {value: key for key, value in aliases.items()}
    )
    assert status == "MATCH"
    assert expected == "Neck_01"


def test_detects_real_semantic_parent_mismatch():
    aliases = {
        "Spine_03": "Spine_03",
        "Clavicle.L": "Clavicle.L",
        "c_spine3": "Spine_03",
        "l_clavicle": "Clavicle.L",
    }
    status, expected = module.compare_semantic_parents(
        "Clavicle.L", {"Clavicle.L": "Spine_03"},
        "c_spine3", {"c_spine3": "root"},
        aliases
    )
    assert status == "MISMATCH"
    assert expected == "Spine_03"


def test_parent_cycles_fail_closed():
    try:
        module.nearest_semantic_parent("A", {"A": "B", "B": "A"}, {})
    except ValueError:
        return
    raise AssertionError("cycle must be rejected")
