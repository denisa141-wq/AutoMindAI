import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DATA = json.loads((ROOT / "assets/external_anatomy_geometry_attachments_v1.json").read_text(encoding="utf-8"))


def test_external_anatomy_catalog_counts_and_tissues():
    assert DATA["counts"]["ecorche_structures"] == 634
    assert DATA["counts"]["ecorche_tissue_counts"] == {
        "bone": 198,
        "cartilage": 42,
        "eye": 4,
        "tooth": 28,
        "deep muscles": 159,
        "superficial muscles": 203,
    }
    assert len(DATA["ecorche_structures"]) == 634
    assert all(item["name"] and item["side"] and item["layer"] for item in DATA["ecorche_structures"])
    assert all(item["fma"] for item in DATA["ecorche_structures"] if item["tissue"] in {"bone", "cartilage"})


def test_opensim_muscle_paths_have_source_frame_coordinates_and_parameters():
    model = DATA["opensim_reference"]
    muscles = model["muscles"]
    assert len(muscles) == 92
    assert sum(len(m["path_points"]) for m in muscles) == 322
    for muscle in muscles:
        assert muscle["path_points"]
        assert muscle["parameters"]["max_isometric_force"] > 0
        assert muscle["parameters"]["optimal_fiber_length"] > 0
        assert muscle["parameters"]["tendon_slack_length"] > 0
        for point in muscle["path_points"]:
            assert point["body_frame"]
            if point["location_m"] is not None:
                assert len(point["location_m"]) == 3
            else:
                assert point["coordinate_status"] == "FUNCTION_OF_JOINT_COORDINATE"
                assert point["dynamic_location"]["coordinate_drivers"]["x"]
                assert point["dynamic_location"]["coordinate_drivers"]["y"]
                assert point["dynamic_location"]["functions"]


def test_source_segment_dimensions_and_joint_reference_are_present():
    model = DATA["opensim_reference"]
    assert len(model["body_segments"]) == 12
    mesh_records = [m for b in model["body_segments"] for m in b["mesh_dimensions_mm"]]
    measured = [m for m in mesh_records if m["dimensions_mm"]]
    assert len(mesh_records) == 19
    assert len(measured) == 19
    assert all(len(m["dimensions_mm"]) == 3 and all(v > 0 for v in m["dimensions_mm"]) for m in measured)
    assert len(model["joints"]) == 12


def test_reference_data_cannot_be_mistaken_for_mhr_skinning():
    assert DATA["rig_target"]["joint_count"] == 126
    assert DATA["rig_target"]["immutable"] is True
    policy = DATA["integration_policy"]
    assert policy["attach_to_mhr"] is False
    assert policy["transfer_skin_weights"] is False
    assert policy["enable_runtime_deformation"] is False
    assert "only after a measured rigid/similarity transform" in policy["mapping_rule"]


def test_variable_foot_sesamoids_are_optional_and_do_not_change_206_bones():
    candidates = DATA["optional_bone_candidates"]
    assert len(candidates) == 4
    assert all(item["canonical_206_counted"] is False for item in candidates)
    assert all(item["geometry_status"] == "NOT_IMPORTED" for item in candidates)
    assert DATA["rig_target"]["joint_count"] == 126
    assert "optional anatomy layer" in DATA["integration_policy"]["accessory_bone_rule"]


def test_reference_document_is_markdown_not_a_data_dump():
    doc = (ROOT / "docs/EXTERNAL_ANATOMY_GEOMETRY_ATTACHMENTS_RU.md").read_text(encoding="utf-8")
    assert doc.lstrip().startswith("# ")
    assert "126" in doc
    assert "skin weights" in doc
