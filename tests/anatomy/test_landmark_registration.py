import numpy as np
import pytest

from tools.anatomy.landmark_registration import fit_rigid_landmarks


def test_recovers_rigid_transform_without_scale():
    source = np.array([[0, 0, 0], [1, 0, 0], [0, 2, 0], [0, 0, 3], [1, 2, 3], [2, 1, 0.5]], dtype=float)
    angle = 0.37
    rotation = np.array([[np.cos(angle), -np.sin(angle), 0], [np.sin(angle), np.cos(angle), 0], [0, 0, 1]])
    translation = np.array([12.0, -4.0, 7.5])
    target = (rotation @ source.T).T + translation
    result = fit_rigid_landmarks(source, target)
    assert np.allclose(result.transform[:3, :3], rotation, atol=1e-10)
    assert np.allclose(result.transform[:3, 3], translation, atol=1e-10)
    assert result.rms < 1e-10 and result.maximum < 1e-10
    assert np.linalg.det(result.transform[:3, :3]) == pytest.approx(1.0)


def test_weighted_fit_reports_residuals():
    source = np.array([[0, 0, 0], [1, 0, 0], [0, 1, 0], [0, 0, 1]], dtype=float)
    target = source + np.array([2.0, 3.0, 4.0])
    target[-1] += np.array([0.1, 0.0, 0.0])
    result = fit_rigid_landmarks(source, target, weights=[5, 5, 5, 1])
    assert result.residuals.shape == (4,)
    assert result.maximum >= result.rms
    assert np.isfinite(result.transform).all()


@pytest.mark.parametrize("points", [
    [[0, 0, 0], [1, 0, 0], [2, 0, 0]],
    [[0, 0, 0], [0, 0, 0], [0, 0, 0]],
])
def test_rejects_collinear_or_degenerate_landmarks(points):
    with pytest.raises(ValueError, match="collinear|degenerate"):
        fit_rigid_landmarks(points, points)


def test_rejects_invalid_weights():
    points = [[0, 0, 0], [1, 0, 0], [0, 1, 0]]
    with pytest.raises(ValueError, match="weights"):
        fit_rigid_landmarks(points, points, weights=[1, 0, 1])
