from tools.anatomy.validate_skull_landmark_registry import validate_registry
import json
from pathlib import Path


def load_registry():
    path = Path(__file__).resolve().parents[2] / "assets" / "skull_landmark_registry.v1.json"
    return json.loads(path.read_text(encoding="utf-8"))


def test_checked_in_registry_is_valid_and_pending():
    data = load_registry()
    assert validate_registry(data) == []
    assert all(item["status"] == "NOT_IDENTIFIED" for item in data["landmarks"])
    assert all(item["coordinate"] is None for item in data["landmarks"])


def test_rejects_units_guess():
    data = load_registry()
    data["coordinate_frame"]["units"] = "mm"
    assert any("units must remain UNKNOWN" in error for error in validate_registry(data))


def test_rejects_scale_or_deformation_policy():
    data = load_registry()
    data["policy"]["allow_scale_fit"] = True
    data["policy"]["allow_nonrigid_fit"] = True
    errors = validate_registry(data)
    assert any("allow_scale_fit" in error for error in errors)
    assert any("allow_nonrigid_fit" in error for error in errors)


def test_rejects_incomplete_landmark_set():
    data = load_registry()
    data["landmarks"].pop()
    assert any("seven required unique landmarks" in error for error in validate_registry(data))


def test_rejects_coordinates_for_unidentified_point():
    data = load_registry()
    data["landmarks"][0]["coordinate"] = [1.0, 2.0, 3.0]
    assert any("unidentified landmark cannot contain coordinates" in error for error in validate_registry(data))
