"""Source-contract tests for two-bone connective-tissue proxy links."""
from pathlib import Path
import json

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "tools" / "create_assistant_glb.py").read_text(encoding="utf-8")
MANIFEST = json.loads((ROOT / "assets" / "avatar_rig_manifest.json").read_text(encoding="utf-8"))


def test_rigged_link_uses_two_vertex_groups_and_armature():
    assert "def create_rigged_link(" in SOURCE
    assert 'obj.vertex_groups.new(name=bone_a)' in SOURCE
    assert 'obj.vertex_groups.new(name=bone_b)' in SOURCE
    assert 'modifier.object = rig' in SOURCE


def test_bilateral_elbow_and_wrist_ligament_links_exist():
    for group in ("ElbowMedial", "ElbowLateral", "WristRetinaculum"):
        assert f'create_rigged_link(f"Ligament_{group}_' in SOURCE
    assert 'for side, sign in (("L", -1.0), ("R", 1.0)):' in SOURCE


def test_bilateral_knee_ligaments_and_tendons_exist():
    for group in ("KneeMedial", "KneeLateral"):
        assert f'create_rigged_link(f"Ligament_{group}_' in SOURCE
    assert 'create_rigged_link(f"Tendon_Patellar_' in SOURCE
    assert 'create_rigged_link(f"Tendon_Achilles_' in SOURCE


def test_connective_tissue_manifest_declares_limits():
    contract = MANIFEST["connective_tissue_system"]
    assert contract["stage"] == 2
    assert contract["status"] == "two_bone_blended_proxy_links"
    assert "PatellarTendon" in contract["bilateral_groups"]
    assert any("not a medically validated" in item.lower() for item in contract["limitations"])
