"""Static contract tests for the separately guarded auxiliary anatomy builder."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_auxiliary_anatomy_contract_is_guarded_and_non_destructive():
    layer = json.loads((ROOT / "assets/anatomical_auxiliary_bones_v1.json").read_text(encoding="utf-8"))
    source = (ROOT / "tools/build_anatomical_auxiliary_armature.py").read_text(encoding="utf-8")

    assert layer["canonical_rig"]["bone_count"] == 126
    assert layer["canonical_rig"]["immutable"] is True
    assert layer["coordinate_frame_status"] == "UNVERIFIED"
    assert len(layer["bones"]) == 8
    assert {b["anatomical_structure"] for b in layer["bones"]} == {"scapula", "radius", "ulna", "fibula"}

    for structure in {"scapula", "radius", "ulna", "fibula"}:
        pair = [b for b in layer["bones"] if b["anatomical_structure"] == structure]
        assert {b["side"] for b in pair} == {"left", "right"}

    for row in layer["bones"]:
        assert row["head_local_m"] is None and row["tail_local_m"] is None
        assert row["joint_center_local_m"] is None and row["orientation_local"] is None
        assert row["source_reference"] is None
        assert row["deformation_enabled"] is False

    assert 'frame_missing = layer.get("coordinate_frame_status") != "VERIFIED"' in source
    assert 'row.get("review_status") != "VERIFIED"' in source
    assert '("uri","license","evidence")' in source
    assert 'joint_center_local_m","head_local_m","tail_local_m' in source
    assert "bone.use_deform=False" in source
    assert "desired_z=quat @ Vector((0.0,0.0,1.0))" in source
    assert "objects_before=set(bpy.data.objects)" in source
    assert "bpy.ops.object.delete" not in source
    assert "if before!=after: raise RuntimeError" in source
