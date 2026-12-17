import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
INVENTORY = ROOT / "docs" / "anatomy" / "skull-component-inventory.json"

def test_skull_components_are_not_named_from_visual_guesswork():
    data = json.loads(INVENTORY.read_text(encoding="utf-8"))
    assert data["totals"]["components"] == 40
    assert len(data["components"]) == 40
    for component in data["components"]:
        assert component["review_status"] == "UNCLASSIFIED"
        assert component["anatomical_label"] is None
        assert component["visual_region"] is None
        assert "candidate_anatomical_label" not in component
        assert "identification_confidence" not in component
    assert "source-axis validation" in data["review_policy"]
