"""Source contract tests for the stage-1 articulated avatar skeleton."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "tools" / "create_assistant_glb.py").read_text(encoding="utf-8")


def test_required_axial_and_shoulder_bones_are_declared():
    required = {
        "Root", "Pelvis", "Spine_01", "Spine_02", "Spine_03",
        "Neck_01", "Neck_02", "Head", "Clavicle.L", "Clavicle.R",
        "UpperArm.L", "UpperArm.R", "Jaw", "Eye.L", "Eye.R",
    }
    declared = set(re.findall(r'^bone\("([^"]+)"', SOURCE, re.MULTILINE))
    assert required <= declared, f"Missing bones: {sorted(required - declared)}"


def test_axial_parent_chain_is_connected():
    declarations = re.findall(
        r'^bone\("([^"]+)",\s*\([^\n]+?\),\s*\([^\n]+?\)(?:,\s*"([^"]+)")?\)',
        SOURCE, re.MULTILINE,
    )
    parents = {name: parent for name, parent in declarations}
    expected = {
        "Pelvis": "Root", "Spine_01": "Pelvis", "Spine_02": "Spine_01",
        "Spine_03": "Spine_02", "Neck_01": "Spine_03",
        "Neck_02": "Neck_01", "Head": "Neck_02",
        "Clavicle.L": "Spine_03", "Clavicle.R": "Spine_03",
        "UpperArm.L": "Clavicle.L", "UpperArm.R": "Clavicle.R",
    }
    for child, parent in expected.items():
        assert parents.get(child) == parent, f"{child} must be parented to {parent}"
    assert parents.get("Root") is None


def test_torso_uses_blended_axial_and_clavicle_weights():
    start = SOURCE.index("def skin_torso_axially")
    end = SOURCE.index("\n\nskin_torso_axially(torso)", start)
    block = SOURCE[start:end]
    for name in ("Pelvis", "Spine_01", "Spine_02", "Spine_03", "Clavicle.L", "Clavicle.R"):
        assert f'"{name}"' in block
    assert 'skin_torso_axially(torso)' in SOURCE
    assert 'skin_to(torso, "Root")' not in SOURCE
