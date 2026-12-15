import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_mhr_126_muscle_registry_is_non_deformable_segment_metadata():
    catalog = json.loads((ROOT / "assets/mhr_126_bone_catalog_ru.json").read_text(encoding="utf-8"))
    registry = json.loads((ROOT / "assets/mhr_126_muscle_bindings.json").read_text(encoding="utf-8"))
    canonical = {bone["name"] for bone in catalog["bones"]}

    assert len(canonical) == 126
    assert registry["schema_version"] == 2
    assert registry["rig"] == "Meta MHR v1.0.1 LOD0"
    assert registry["expected_bone_count"] == 126
    assert registry["entry_count"] == 26
    assert registry["status"] == "COARSE_SEGMENT_PROXY_ONLY"
    assert len(registry["muscles"]) == 26

    ids = set()
    for entry in registry["muscles"]:
        assert entry["id"] not in ids
        ids.add(entry["id"])
        assert entry["mapping_kind"] == "coarse_segment_proxy"
        assert entry["landmark_status"] == "coordinates_pending_surface_landmark_review"
        assert len(entry["segment_bones"]) == 2
        assert len(set(entry["segment_bones"])) == 2
        assert set(entry["segment_bones"]).issubset(canonical)
        assert "origin_bone" not in entry and "insertion_bone" not in entry

    by_id = {entry["id"]: entry for entry in registry["muscles"]}
    assert by_id["BicepsBrachii_L"]["segment_bones"][0] == "l_uparm"
    assert by_id["BicepsBrachii_R"]["segment_bones"][0] == "r_uparm"


def test_unreal_loader_is_fail_closed_and_never_mutates_skeleton():
    header = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Public/MhrMuscleBindingRegistryComponent.h").read_text(encoding="utf-8")
    source = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/MhrMuscleBindingRegistryComponent.cpp").read_text(encoding="utf-8")
    assert "CanDriveDeformation() const { return false; }" in header
    assert "RefSkeleton.GetRawBoneNum() != ExpectedBoneCount" in source
    assert "CanonicalNames.Contains(Name)" in source
    assert "MeshNames.Contains(Name)" in source
    assert "Bindings = MoveTemp(Candidate)" in source
    assert "SetSkeletalMesh" not in source
    assert "SetRefPose" not in source
    assert "SetBone" not in source
