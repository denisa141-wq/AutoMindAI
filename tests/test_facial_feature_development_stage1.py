import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SPEC = ROOT / "assets" / "facial_feature_development_v1.json"


def test_facial_preview_uses_exposure_safe_surface_lighting():
    source = (ROOT / "tools" / "render_mhr_skeleton_preview.py").read_text(encoding="utf-8")
    assert "light_data.energy = 85" in source
    assert "fill_data.energy = 28" in source
    assert 'background.inputs["Strength"].default_value = 0.18' in source
    assert "scene.view_settings.exposure = -0.8" in source
    assert "MHR_Facial_Preview_Neutral_Matte" in source
    assert 'principled.inputs["Roughness"].default_value = 0.88' in source
    assert "mesh.data = mesh.data.copy()" in source
    assert "mesh.data.materials.clear()" in source
    assert 'scene.render.engine = "BLENDER_WORKBENCH"' in source
    assert 'shading.color_type = "MATERIAL"' in source
    assert "shading.show_cavity = True" in source


def test_facial_feature_spec_preserves_canonical_mhr_rig():
    data = json.loads(SPEC.read_text(encoding="utf-8"))
    rig = data["canonical_rig"]
    assert rig["expected_joint_count"] == 126
    assert rig["skeleton_editing"] is False
    assert rig["bind_pose_editing"] is False
    assert rig["skin_weight_editing"] is False
    guard = data["non_regression"]
    assert guard["preserve_all_126_joint_names_and_hierarchy"] is True
    assert guard["preserve_bind_pose"] is True
    assert guard["preserve_skin_weights"] is True
    assert guard["work_on_disposable_copy"] is True


def test_nose_and_ears_have_anatomical_regions_and_review_views():
    features = json.loads(SPEC.read_text(encoding="utf-8"))["features"]
    assert {"radix", "bridge", "dorsum", "tip", "columella", "alar_left", "alar_right"} <= set(features["nose"]["geometry_regions"])
    assert features["nose"]["integration"] == "continuous_with_face_surface"
    assert {"helix", "antihelix", "concha", "tragus", "antitragus", "lobule"} <= set(features["ears"]["geometry_regions"])
    assert features["ears"]["new_skeleton_joints"] is False


def test_lips_and_brows_retain_existing_expression_contract():
    features = json.loads(SPEC.read_text(encoding="utf-8"))["features"]
    assert {"mouthSmileLeft", "mouthSmileRight", "mouthPucker", "jawOpen"} <= set(features["lips"]["preserve_existing_channels"])
    assert {"browDownLeft", "browDownRight", "browInnerUpLeft", "browInnerUpRight"} <= set(features["eyebrows"]["preserve_existing_channels"])
    assert features["eyebrows"]["preserve_existing_groom_objects"] is True


def test_new_semantic_targets_are_not_claimed_as_verified_asset_morphs():
    data = json.loads(SPEC.read_text(encoding="utf-8"))
    for feature in data["features"].values():
        assert feature["target_binding_status"] != "verified"
    assert data["acceptance"]["production_approval"] is False
    assert data["status"] == "stage1_contract_only_geometry_pending"
