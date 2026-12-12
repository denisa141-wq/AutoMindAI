"""Static contract tests for the procedural head-shaping pass."""
from pathlib import Path


def test_head_generator_has_smooth_anatomical_regions():
    root = Path(__file__).resolve().parents[1]
    source = (root / "tools" / "create_assistant_glb.py").read_text(encoding="utf-8")
    required = (
        "def _head_gaussian(value, center, width):",
        "# Cheekbone volume and temporal transition.",
        "# Recessed orbital regions with a subtle supraorbital/brow transition.",
        "# Continuous bridge, tip and alar transitions; avoid a detached primitive nose.",
        "# Subtle perioral support, philtrum transition and chin pad.",
        "vertex.co.y -= 0.028 * bridge + 0.042 * tip + 0.014 * alae",
        "vertex.co.y += 0.012 * orbit",
    )
    for marker in required:
        assert marker in source


def test_head_shaping_is_bounded_and_keeps_face_axis_contract():
    root = Path(__file__).resolve().parents[1]
    source = (root / "tools" / "create_assistant_glb.py").read_text(encoding="utf-8")
    assert "face points toward -Y" in source
    assert "front = max(0.0, min(1.0," in source
    assert "head.data.update()" in source
