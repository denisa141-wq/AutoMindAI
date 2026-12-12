"""Source-contract tests for the first-pass rig-bound avatar muscle system."""
from pathlib import Path
import json

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "tools" / "create_assistant_glb.py").read_text(encoding="utf-8")
MANIFEST = json.loads((ROOT / "assets" / "avatar_rig_manifest.json").read_text(encoding="utf-8"))


def test_muscle_volumes_are_created_and_bound_to_the_armature():
    assert "def create_muscle_volume(" in SOURCE
    assert "skin_to(obj, bone_name)" in SOURCE
    assert "MUSCLE_CONTOUR = material(" in SOURCE


def test_bilateral_upper_body_muscle_groups_exist():
    for group in (
        "Deltoid", "BicepsBrachii", "TricepsBrachii",
        "ForearmFlexors", "ForearmExtensors",
        "PectoralisMajor", "LatissimusDorsi",
    ):
        assert f'create_muscle_volume(f"Muscle_{group}_' in SOURCE
    assert 'for side, sign in (("L", -1.0), ("R", 1.0)):' in SOURCE


def test_bilateral_lower_body_muscle_groups_exist():
    for group in ("GluteusMaximus", "Quadriceps", "Hamstrings", "Gastrocnemius", "TibialisAnterior"):
        assert f'create_muscle_volume(f"Muscle_{group}_' in SOURCE


def test_central_abdominal_groups_exist():
    assert 'create_muscle_volume("Muscle_RectusAbdominis_Upper"' in SOURCE
    assert 'create_muscle_volume("Muscle_RectusAbdominis_Lower"' in SOURCE


def test_back_and_gluteal_contours_project_beyond_the_back_surface():
    assert "(sign * 0.335, 0.305, 1.105)" in SOURCE
    assert "(sign * 0.135, 0.275, 0.585)" in SOURCE


def test_manifest_documents_muscle_stage_and_limitations():
    contract = MANIFEST["muscle_system"]
    assert contract["stage"] == 1
    assert contract["status"] == "first_pass_rig_bound_contour_volumes"
    assert "Quadriceps" in contract["bilateral_groups"]
    assert "RectusAbdominis_Upper" in contract["central_groups"]
    assert any("not a production" in item.lower() for item in contract["limitations"])
