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
        "joints": [{"id": "hip_l", "parent_bone": "pelvis", "child_bone": "femur_l", "center": [0, 0, 0]}],
        "muscles": [{
            "id": "gluteus_l", "rest_length": 2,
            "origin": {"bone": "pelvis", "local": [0, 0, 0]},
            "insertion": {"bone": "femur_l", "local": [0, 0, 0]}, "crossed_joints": ["hip_l"]
        }],
        "tendons": [{"id": "gluteus_l_tendon", "muscle": "gluteus_l", "bone": "femur_l", "end": "insertion", "rest_length": 1}],
    }


def valid_obj():
    return "o gluteus_l\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\no gluteus_l_tendon\n"


def test_valid_reference_payload_passes_and_matches_obj_names():
    result = MODULE.validate_payload(sample_payload(), valid_obj())
    assert result["status"] == "PASS"
    assert result["counts"] == {
        "bones": 2, "joints": 1, "muscles": 1, "tendons": 1,
        "obj_objects": 2, "obj_vertices": 3, "obj_faces": 1
    }
    assert result["bone_roots"] == ["pelvis"]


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
    result = MODULE.validate_payload(model, valid_obj())
    assert result["status"] == "FAIL"
    assert any("bone names: duplicate identifiers" in item for item in result["errors"])


def test_parent_cycle_is_rejected():
    model = sample_payload()
    model["bones"][0]["parent"] = "femur_l"
    result = MODULE.validate_payload(model, valid_obj())
    assert result["status"] == "FAIL"
    assert any("parent cycle" in item for item in result["errors"])


def test_invalid_obj_face_index_is_rejected():
    result = MODULE.validate_payload(sample_payload(), "o gluteus_l\nv 0 0 0\nf 1 2 9\no gluteus_l_tendon\n")
    assert result["status"] == "FAIL"
    assert any("invalid face vertex index" in item for item in result["errors"])


def test_non_finite_bone_coordinate_is_rejected():
    model = sample_payload()
    model["bones"][0]["head"] = [0, float("nan"), 0]
    result = MODULE.validate_payload(model, valid_obj())
    assert result["status"] == "FAIL"
    assert any("non-finite head vector" in item for item in result["errors"])


def test_malformed_record_types_fail_without_crashing():
    model = sample_payload()
    model["bones"].append({"name": ["not", "hashable"], "parent": {"bad": "parent"}})
    model["joints"][0]["parent_bone"] = {"bad": "bone"}
    model["muscles"][0]["origin"] = None
    model["tendons"][0]["muscle"] = ["not", "hashable"]
    result = MODULE.validate_payload(model, valid_obj())
    assert result["status"] == "FAIL"
    assert any("invalid identifier" in item for item in result["errors"])
    assert any("origin must be an object" in item for item in result["errors"])


def test_boolean_is_not_accepted_as_numeric_measurement():
    model = sample_payload()
    model["muscles"][0]["rest_length"] = True
    result = MODULE.validate_payload(model, valid_obj())
    assert result["status"] == "FAIL"
    assert any("invalid rest_length" in item for item in result["errors"])


def test_falsey_non_string_parent_is_rejected_not_counted_as_root():
    model = sample_payload()
    model["bones"][1]["parent"] = []
    result = MODULE.validate_payload(model, valid_obj())
    assert result["status"] == "FAIL"
    assert any("unknown/invalid parent" in item for item in result["errors"])
    assert result["bone_roots"] == ["pelvis"]
