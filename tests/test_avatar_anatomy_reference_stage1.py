import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
CATALOG = ROOT / "assets" / "avatar_anatomy_reference.json"


def test_anatomy_reference_catalog_is_valid_and_traceable():
    data = json.loads(CATALOG.read_text(encoding="utf-8"))
    assert data["schema_version"] == 1
    assert data["status"] == "reference_catalog_stage1"
    assert len(data["sources"]) >= 3
    source_ids = {source["id"] for source in data["sources"]}
    muscle_ids = [muscle["id"] for muscle in data["muscles"]]
    assert len(muscle_ids) == len(set(muscle_ids))
    assert len(muscle_ids) >= 18
    for muscle in data["muscles"]:
        assert muscle["origin"].strip()
        assert muscle["insertion"].strip()
        assert muscle["actions"]
        assert muscle["fiber_architecture"]
        assert muscle["source_ids"]
        assert set(muscle["source_ids"]).issubset(source_ids)


def test_anatomy_catalog_does_not_claim_medical_validation():
    data = json.loads(CATALOG.read_text(encoding="utf-8"))
    assert "not" in data["evidence_policy"].lower()
    assert any("medically validated" in gate.lower() for gate in data["implementation_gates"])
