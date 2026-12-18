import sys
from pathlib import Path
import numpy as np
import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "anatomy"))
from skull_pair_guard import (
    apply_shared_registration,
    relative_transform,
    validate_object_transform,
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
    with pytest.raises(ValueError, match="scale/shear"):
        validate_rigid_transform(bad)
    bad = np.eye(4)
    bad[0, 1] = 0.2
    with pytest.raises(ValueError, match="scale/shear"):
        validate_rigid_transform(bad)


def test_rejects_reflection():
    bad = np.eye(4)
    bad[0, 0] = -1
    with pytest.raises(ValueError, match="right-handed"):
        validate_rigid_transform(bad)


def test_object_transform_allows_distinct_nonuniform_scales():
    skull = make_transform([0.089, 0.091, 0.087], [0, 0, 0])
    jaw = make_transform([0.061, 0.059, 0.063], [0, 0, 0])
    validate_object_transform(skull, "cranium")
    validate_object_transform(jaw, "mandible")


@pytest.mark.parametrize(
    "bad",
    [
        np.zeros((4, 4)),
        np.array([[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0], [0, 0, 1, 1.0]]),
        np.array([[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, np.nan, 0], [0, 0, 0, 1.0]]),
    ],
)
def test_rejects_singular_non_affine_or_non_finite_object_matrices(bad):
    with pytest.raises(ValueError):
        validate_object_transform(bad)


def test_shared_registration_rejects_singular_source_object():
    skull = np.eye(4)
    skull[2, 2] = 0
    with pytest.raises(ValueError, match="invertible"):
        apply_shared_registration(skull, np.eye(4), np.eye(4))
