# Rigid landmark registration method

Status: implemented as a diagnostic utility; not yet used to move the supplied skull STL pair or attach meshes to MHR.

## Research basis

The implementation adopts the rigid, landmark-based registration pattern documented by CraniumPy and the rigid no-scale registration gate already specified for AutoMindAI. It uses a weighted Kabsch/SVD solution rather than importing CraniumPy code. No upstream source code, mesh, template, or clinical data is copied.

CraniumPy is Apache-2.0. Any future code reuse must retain the license and applicable notices. The OpenMandible repository provides a useful biomechanical reference, including separate muscle origin/insertion surface pairs and directed boundary conditions, but the inspected repository revision has no standalone license file. Do not copy its code or meshes unless the rights are confirmed. CMFreg documents stable cranial-base registration concepts; the repository README states Apache-2.0, but its license file should be independently retained and checked before any code reuse.

## Utility contract

- Input: paired source and target 3D landmarks in the same explicitly documented physical units.
- Minimum: three paired, non-collinear landmarks; six or more spatially distributed points are recommended for skull calibration.
- Output: a proper right-handed 4x4 rigid transform mapping source to target, per-landmark residuals, weighted RMS, maximum residual and geometric rank.
- Scale, shear and reflection are not fitted.
- Degenerate/collinear point sets, mismatched arrays, non-finite coordinates and invalid weights are rejected.
- The function does not read or modify meshes, infer anatomical landmarks, determine units/axes, or approve a TMJ pivot.

## Required use in the skull workflow

Before running this utility on production skull data, a reviewer must identify homologous points on the same source pair and record their anatomical name, left/right designation, coordinate frame, units, source evidence and review status. Candidate points include cranial-base landmarks and bilateral condylar/temporal articular landmarks. The STL units and axis handedness must be resolved independently first.

A numerical fit is diagnostic only. Review residuals and the fitted overlay on a disposable scene. Do not apply a transform to the canonical MHR rig or source meshes until neutral alignment, bilateral joint fit and jaw articulation have been visually reviewed.

## Protected invariants

- Preserve the official MHR-126 joint names, hierarchy, rest/bind pose, skin weights and facial runtime.
- Keep cranium and mandible as separate immutable source objects.
- Do not infer the jaw pivot from c_jaw, a centroid, an AABB, or the symmetry plane.
- Do not transfer skin weights or deform the source meshes.
- Unreal Engine 5.6 Editor/runtime remains SKIPPED_BY_USER for the current work cycle and is not a passed validation.
