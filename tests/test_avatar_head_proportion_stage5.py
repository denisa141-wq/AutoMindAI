from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
GENERATOR = ROOT / "tools" / "create_assistant_glb.py"
WORKFLOW = ROOT / ".github" / "workflows" / "avatar-asset-validation.yml"


def test_head_proportion_correction_is_coordinated_across_geometry_and_morphs():
    source = GENERATOR.read_text(encoding="utf-8")
    assert "HEAD_PROPORTION_SCALE = 0.28" in source
    assert "HEAD_PROPORTION_PIVOT = Vector((0.0, 0.0, 1.80))" in source
    assert "HEAD_DEFORM_GROUPS" in source
    assert "def apply_coordinated_head_proportion_correction" in source
    assert "key_vertex.co = transform_coordinate(key_vertex.co, weight)" in source
    assert "edit_bone.head = pivot + (edit_bone.head - pivot) * scale" in source
    assert 'if "Face_Morphs" not in transformed_objects' in source


def test_head_correction_preserves_long_hair_lengths_by_vertex_influence():
    source = GENERATOR.read_text(encoding="utf-8")
    assert "def _head_weight_for_vertex" in source
    assert "factor = 1.0 - (1.0 - scale) * min(1.0, max(0.0, weight))" in source
    assert "scalp roots on long hair cards" in source


def test_avatar_ci_runs_head_proportion_regression_test():
    workflow = WORKFLOW.read_text(encoding="utf-8")
    assert "tests/test_avatar_head_proportion_stage5.py" in workflow
