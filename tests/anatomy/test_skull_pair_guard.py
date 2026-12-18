import sys
from pathlib import Path
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "anatomy"))
from skull_pair_guard import (
    apply_shared_registration,
    relative_transform,
    validate_rigid_transform,
)


def make_transform(scale, translation):
    matrix = np.eye(4)
    matrix[:3, :3] = np.diag(scale)
    matrix[:3, 3] = translation
    return matrix


def test_shared_rigid_transform_preserves_relative_pose_and_distinct_scales():
    skull = make_transform([0.089] * 3, [1.2, -0.3, 0.8])
    jaw = make_transform([0.061] * 3, [1.25, -0.28, 0.72])
    angle = np.deg2rad(23.0)
    registration = np.eye(4)
    registration[:3, :3] = [
        [np.cos(angle), -np.sin(angle), 0],
        [np.sin(angle), np.cos(angle), 0],
        [0, 0, 1],
    ]
    registration[:3, 3] = [0.4, 0.2, -0.1]
    before = relative_transform(skull, jaw)
    skull_after, jaw_after = apply_shared_registration(skull, jaw, registration)
    np.testing.assert_allclose(
        relative_transform(skull_after, jaw_after), before, atol=1e-12
    )
    np.testing.assert_allclose(np.linalg.norm(skull_after[:3, :3], axis=0), [0.089] * 3)
    np.testing.assert_allclose(np.linalg.norm(jaw_after[:3, :3], axis=0), [0.061] * 3)


def test_rejects_scale_or_shear_in_registration():
    bad = np.eye(4)
    bad[0, 0] = 0.001
    try:
        validate_rigid_transform(bad)
    except ValueError as exc:
        assert "scale/shear" in str(exc)
    else:
        raise AssertionError("scale transform must be rejected")


def test_rejects_reflection():
    bad = np.eye(4)
    bad[0, 0] = -1
    try:
        validate_rigid_transform(bad)
    except ValueError as exc:
        assert "right-handed" in str(exc)
    else:
        raise AssertionError("reflection must be rejected")
