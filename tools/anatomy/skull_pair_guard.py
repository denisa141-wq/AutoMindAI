"""Safe shared-transform utilities for the AutoMindAI skull/mandible pair.

This module deliberately does not register skull and mandible independently.
It left-multiplies both existing object transforms by one shared rigid transform,
so their original relative transform (including distinct node scales) is retained.
"""
from __future__ import annotations

import numpy as np


def validate_object_transform(matrix: np.ndarray, name: str = "object") -> np.ndarray:
    """Validate a finite, invertible affine object-world matrix.

    Object transforms may contain rotation and non-uniform scale. They are not
    required to be rigid; only the shared registration must be rigid.
    """
    m = np.asarray(matrix, dtype=np.float64)
    if m.shape != (4, 4) or not np.isfinite(m).all():
        raise ValueError(f"{name} transform must be a finite 4x4 matrix")
    if not np.allclose(m[3], [0, 0, 0, 1], atol=1e-7, rtol=0):
        raise ValueError(f"{name} transform must be affine with homogeneous last row [0,0,0,1]")
    sign, logdet = np.linalg.slogdet(m[:3, :3])
    if sign == 0 or not np.isfinite(logdet):
        raise ValueError(f"{name} transform must have an invertible 3x3 linear part")
    return m


def validate_rigid_transform(matrix: np.ndarray, atol: float = 1e-7) -> np.ndarray:
    m = np.asarray(matrix, dtype=np.float64)
    if m.shape != (4, 4) or not np.isfinite(m).all():
        raise ValueError("transform must be a finite 4x4 matrix")
    if not np.allclose(m[3], [0, 0, 0, 1], atol=atol, rtol=0):
        raise ValueError("transform must be affine with homogeneous last row [0,0,0,1]")
    r = m[:3, :3]
    if not np.allclose(r.T @ r, np.eye(3), atol=atol, rtol=0):
        raise ValueError("shared registration must be rigid; scale/shear is forbidden")
    if not np.isclose(np.linalg.det(r), 1.0, atol=atol, rtol=0):
        raise ValueError("shared registration must be right-handed; reflection is forbidden")
    return m


def relative_transform(cranium_world: np.ndarray, mandible_world: np.ndarray) -> np.ndarray:
    """Mandible transform expressed in the cranium object's local frame."""
    c = validate_object_transform(cranium_world, "cranium")
    j = validate_object_transform(mandible_world, "mandible")
    return np.linalg.solve(c, j)


def apply_shared_registration(
    cranium_world: np.ndarray,
    mandible_world: np.ndarray,
    shared_registration: np.ndarray,
    atol: float = 1e-7,
) -> tuple[np.ndarray, np.ndarray]:
    """Apply one rigid registration to both objects without baking/changing scales."""
    c = validate_object_transform(cranium_world, "cranium")
    j = validate_object_transform(mandible_world, "mandible")
    g = validate_rigid_transform(shared_registration, atol=atol)
    before = relative_transform(c, j)
    c_new, j_new = g @ c, g @ j
    after = relative_transform(c_new, j_new)
    if not np.allclose(before, after, atol=atol, rtol=0):
        raise AssertionError("internal safety check failed: relative skull/jaw transform changed")
    return c_new, j_new


def audit_pair(cranium_world: np.ndarray, mandible_world: np.ndarray) -> dict:
    """Return measurable transform facts; does not modify input matrices."""
    c = validate_object_transform(cranium_world, "cranium")
    j = validate_object_transform(mandible_world, "mandible")

    def scales(m):
        return np.linalg.norm(m[:3, :3], axis=0).tolist()

    return {
        "cranium_object_scale": scales(c),
        "mandible_object_scale": scales(j),
        "relative_transform_mandible_in_cranium": relative_transform(c, j).tolist(),
        "warning": "Do not normalize or independently register these objects before verifying the source coordinate frame.",
    }
