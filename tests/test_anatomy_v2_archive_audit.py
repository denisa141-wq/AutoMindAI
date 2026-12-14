import importlib.util
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("anatomy_audit", ROOT / "tools" / "audit_anatomy_v2_archive.py")
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


def sample_payload():
    return {
        "units": {"length": "cm", "angle": "deg"},
        "frame": "+Z up, -Y forward, X lateral, neutral pose",
        "bones": [
            {"name": "pelvis", "parent": "", "head": [0, 0, 0], "tail": [0, 0, 1]},
            {"name": "femur_l", "parent": "pelvis", "head": [1, 0, 0], "tail": [1, 0, -1]},
        ],
        "joints": [{"id": "hip_l", "parent_bone": "pelvis", "child_bone": "femur_l"}],
        "muscles": [{
            "id": "gluteus_l", "origin": {"bone": "pelvis", "local": [0, 0, 0]},
            "insertion": {"bone": "femur_l", "local": [0, 0, 0]}, "crossed_joints": ["hip_l"]
        }],
        "tendons": [{"id": "gluteus_l_tendon", "muscle": "gluteus_l", "bone": "femur_l", "end": "insertion"}],
    }


def test_valid_reference_payload_passes_and_matches_obj_names():
    model = sample_payload()
    result = MODULE.validate_payload(model, "o gluteus_l\no gluteus_l_tendon\n")
    assert result["status"] == "PASS"
    assert result["counts"] == {"bones": 2, "joints": 1, "muscles": 1, "tendons": 1, "obj_objects": 2}


def test_unknown_bone_and_obj_name_mismatch_fail_closed():
    model = sample_payload()
    model["muscles"][0]["origin"]["bone"] = "missing_bone"
    result = MODULE.validate_payload(model, "o wrong_object\n")
    assert result["status"] == "FAIL"
    assert any("unknown origin bone" in item for item in result["errors"])
    assert any("OBJ names mismatch" in item for item in result["errors"])


def test_duplicate_bone_names_are_rejected():
    model = sample_payload()
    model["bones"].append(dict(model["bones"][0]))
    result = MODULE.validate_payload(model, "o gluteus_l\no gluteus_l_tendon\n")
    assert result["status"] == "FAIL"
    assert any("bone names: duplicate identifiers" in item for item in result["errors"])
