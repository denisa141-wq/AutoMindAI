import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PROFILE = ROOT / "assets" / "avatar_proportion_profile.json"
DOC = ROOT / "docs" / "AVATAR_PROPORTION_LANDMARKS_STAGE2.md"


def test_proportion_profile_has_bounded_human_scale_targets():
    data = json.loads(PROFILE.read_text(encoding="utf-8"))
    assert data["schema_version"] == 1
    assert data["status"] == "reference_targets_not_yet_applied_to_mesh"
    targets = data["proportion_targets"]
    for key in (
        "head_height_to_stature",
        "head_width_to_stature",
        "biacromial_width_to_stature",
        "pelvis_width_to_stature",
        "torso_length_shoulder_to_pelvis_to_stature",
        "upper_limb_length_to_stature",
        "lower_limb_length_to_stature",
    ):
        item = targets[key]
        assert 0 < item["min"] < item["target"] < item["max"] < 1


def test_required_landmarks_are_finite_and_normalized():
    data = json.loads(PROFILE.read_text(encoding="utf-8"))
    landmarks = data["normalized_landmarks"]
    required = {name for name, value in landmarks.items() if value["required"]}
    assert len(required) >= 16
    for name in required:
        z = landmarks[name]["z"]
        assert isinstance(z, (int, float))
        assert 0 <= z <= 1


def test_profile_preserves_rigging_and_evidence_gates():
    data = json.loads(PROFILE.read_text(encoding="utf-8"))
    requirements = " ".join(data["rigging_requirements"]).lower()
    assert "scapula" in requirements
    assert "normalized" in requirements
    assert "morph" in requirements
    assert "not clinical anthropometry" in data["evidence_policy"].lower()
    assert DOC.exists()
    doc = DOC.read_text(encoding="utf-8").lower()
    assert "ue 5.6" in doc
    assert "49%" in doc
