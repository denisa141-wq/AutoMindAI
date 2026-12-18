#!/usr/bin/env python3
"""Auditable rigid landmark registration (no scale, no mesh mutation).

Input points are paired in the same documented coordinate units. The returned
4x4 matrix maps source points into target coordinates. This module deliberately
knows nothing about skull anatomy: callers must supply reviewed homologous
landmarks and retain their provenance.
"""
from __future__ import annotations

from dataclasses import dataclass
import numpy as np


@dataclass(frozen=True)
class RegistrationResult:
    transform: np.ndarray
    residuals: np.ndarray
    rms: float
    maximum: float
    source_rank: int
    target_rank: int


def _points(value, name: str) -> np.ndarray:
    points = np.asarray(value, dtype=np.float64)
    if points.ndim != 2 or points.shape[1] != 3:
        raise ValueError(f"{name} must have shape (N, 3)")
    if len(points) < 3:
        raise ValueError("at least three landmark pairs are required")
    if not np.isfinite(points).all():
        raise ValueError(f"{name} contains non-finite coordinates")
    return points


def fit_rigid_landmarks(source, target, weights=None, *, rank_tolerance=1e-8) -> RegistrationResult:
    """Fit a proper rigid transform with weighted Kabsch; scaling is forbidden."""
    src = _points(source, "source")
    dst = _points(target, "target")
    if src.shape != dst.shape:
        raise ValueError("source and target must contain the same number of paired landmarks")

    if weights is None:
        w = np.ones(len(src), dtype=np.float64)
    else:
        w = np.asarray(weights, dtype=np.float64)
        if w.shape != (len(src),) or not np.isfinite(w).all() or np.any(w <= 0):
            raise ValueError("weights must be finite, positive, and have shape (N,)")
    w = w / w.sum()

    src_center = np.sum(src * w[:, None], axis=0)
    dst_center = np.sum(dst * w[:, None], axis=0)
    x = src - src_center
    y = dst - dst_center
    src_rank = int(np.linalg.matrix_rank(x * np.sqrt(w[:, None]), tol=rank_tolerance))
    dst_rank = int(np.linalg.matrix_rank(y * np.sqrt(w[:, None]), tol=rank_tolerance))
    if src_rank < 2 or dst_rank < 2:
        raise ValueError("landmarks are collinear or geometrically degenerate")

    covariance = (x * w[:, None]).T @ y
    u, _, vt = np.linalg.svd(covariance)
    correction = np.eye(3)
    correction[2, 2] = np.linalg.det(vt.T @ u.T)
    rotation = vt.T @ correction @ u.T
    if not np.isfinite(rotation).all() or np.linalg.det(rotation) <= 0:
        raise ValueError("failed to produce a finite right-handed rotation")
    if not np.allclose(rotation.T @ rotation, np.eye(3), atol=1e-8, rtol=0):
        raise ValueError("fitted rotation is not orthonormal")

    translation = dst_center - rotation @ src_center
    transform = np.eye(4, dtype=np.float64)
    transform[:3, :3] = rotation
    transform[:3, 3] = translation
    fitted = (rotation @ src.T).T + translation
    residuals = np.linalg.norm(fitted - dst, axis=1)
    rms = float(np.sqrt(np.sum(w * residuals**2)))
    return RegistrationResult(transform, residuals, rms, float(residuals.max()), src_rank, dst_rank)
