import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
INVENTORY = ROOT / "docs" / "anatomy" / "skull-component-inventory.json"

def test_skull_components_are_not_named_from_visual_guesswork():
    data = json.loads(INVENTORY.read_text(encoding="utf-8"))
    assert data["totals"]["components"] == 40
    assert len(data["components"]) == 40
    for component in data["components"]:
        assert component["review_status"] in {"UNCLASSIFIED", "PROVISIONAL_IDENTIFICATION"}
        # Provisional candidates remain separate from approved anatomical labels.
        assert component["anatomical_label"] is None
        assert component["visual_region"] is None
        if component["review_status"] == "PROVISIONAL_IDENTIFICATION":
            assert component["candidate_anatomical_label"]
            assert component["candidate_visual_region"]
            assert component["identification_confidence"] in {"low", "medium", "high"}
            assert component["identification_evidence"]
        else:
            assert "candidate_anatomical_label" not in component
            assert "identification_confidence" not in component
    assert "axis semantics" in data["coordinate_note"].lower()
    assert "do not promote candidates" in data["identification_note"]
