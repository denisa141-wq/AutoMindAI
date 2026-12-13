import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MAPPING = ROOT / "assets" / "mhr_skeleton_mapping_v1.json"


def test_mhr_mapping_contract_is_explicit_and_one_to_one():
    data = json.loads(MAPPING.read_text(encoding="utf-8"))
    rows = data["mappings"]
    assert data["status"] == "mapping_contract_only_transfer_not_yet_performed"
    assert data["mapped_body_joint_count"] == 47
    assert len(rows) == 47
    assert len({row["target_joint"] for row in rows}) == len(rows)
    assert len({row["source_bone"] for row in rows}) == len(rows)
    assert all(row["transform_conversion"] == "REQUIRED_VALIDATION" for row in rows)
    assert all(row["skin_weight_transfer"] == "NOT_PERFORMED" for row in rows)


def test_legacy_and_hair_rigs_are_preserved():
    data = json.loads(MAPPING.read_text(encoding="utf-8"))
    preserved = data["preserved_without_mhr_replacement"]
    assert "Hair.* secondary joints" in preserved
    assert any("legacy armature" in item for item in preserved)
    assert any("facial controls" in item for item in preserved)


if __name__ == "__main__":
    test_mhr_mapping_contract_is_explicit_and_one_to_one()
    test_legacy_and_hair_rigs_are_preserved()
    print("MHR skeleton transfer contract tests: PASS (2/2)")
