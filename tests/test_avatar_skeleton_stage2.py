"""Source contract tests for the full-body articulated avatar skeleton."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "tools" / "create_assistant_glb.py").read_text(encoding="utf-8")
MANIFEST = __import__("json").loads(
    (ROOT / "assets" / "avatar_rig_manifest.json").read_text(encoding="utf-8")
)


def test_stage_two_generates_bilateral_limb_chains():
    assert 'for side, sign in (("L", -1.0), ("R", 1.0)):' in SOURCE
    for marker in (
        'bone(f"Forearm.{side}"',
        'bone(f"Hand.{side}"',
        'bone(f"Thumb.{side}.01"',
        'bone(f"Thigh.{side}"',
        'bone(f"Shin.{side}"',
        'bone(f"Foot.{side}"',
        'bone(f"Toe.{side}"',
        'bone(f"Finger.{digit}.{side}.{index:02d}"',
    ):
        assert marker in SOURCE


def test_every_finger_has_three_phalanges_and_thumb_has_two():
    assert '("Index", -0.060, 0.135)' in SOURCE
    assert '("Middle", -0.020, 0.155)' in SOURCE
    assert '("Ring", 0.020, 0.145)' in SOURCE
    assert '("Pinky", 0.060, 0.115)' in SOURCE
    assert "segment_lengths = (length * 0.38, length * 0.34, length * 0.28)" in SOURCE
    assert 'bone(f"Thumb.{side}.02"' in SOURCE


def test_limb_mesh_segments_are_bound_to_matching_deform_bones():
    assert "def create_rig_segment(" in SOURCE
    assert "skin_to(obj, bone_name)" in SOURCE
    for token in ("UpperArm_", "Forearm_", "Hand_", "Thigh_", "Shin_", "Foot_", "Toe_"):
        assert token in SOURCE
    assert 'bone_name = f"Finger.{digit}.{side}.{index:02d}"' in SOURCE
    assert 'create_rig_segment(f"{bone_name}_Mesh"' in SOURCE


def test_manifest_requires_all_limb_joints():
    required = set(MANIFEST["required_joints"])
    for side in ("L", "R"):
        for name in ("UpperArm", "Forearm", "Hand", "Thumb"):
            if name == "Thumb":
                required_names = {f"Thumb.{side}.01", f"Thumb.{side}.02"}
            else:
                required_names = {f"{name}.{side}"}
            assert required_names <= required
        assert {f"{name}.{side}" for name in ("Thigh", "Shin", "Foot", "Toe")} <= required
        for digit in ("Index", "Middle", "Ring", "Pinky"):
            assert {f"Finger.{digit}.{side}.{i:02d}" for i in range(1, 4)} <= required
