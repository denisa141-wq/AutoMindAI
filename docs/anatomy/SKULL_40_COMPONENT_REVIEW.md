# Skull 40-component anatomical review

## Current classification status

All 40 connected mesh components remain **UNCLASSIFIED**. The six-view render is a geometry-indexing aid only. Component position, color, size, centroid and apparent shape are not sufficient evidence to assign an anatomical bone name.

The earlier provisional labels (frontal, occipital, parietal and temporal candidates) are withdrawn from the machine-readable inventory until the source-scene coordinate orientation and the component-to-bone correspondence are independently verified against the original anatomical source and trusted references.

## Interpretation

The 40 entries are connected mesh islands, not necessarily 40 anatomical bones. A single anatomical bone may be represented by multiple disconnected islands. Small islands may be anatomical structures, detached fragments, or export/modeling artifacts. No island is to be deleted or merged on size alone.

## Required review evidence

For each component, record:
- anatomical name and side only when supported by the source scene and trusted anatomical references;
- the source-scene axes and anatomical left/right mapping;
- the views and landmarks supporting the identification;
- whether the island is an intended separate structure, disconnected fragment, or artifact;
- confidence, reviewer, review date and disposition rationale.

Until that evidence is recorded, keep the component status `UNCLASSIFIED`. Do not infer bone identity from the six-view render alone.

## Source and geometry audit

Source: Open Anatomy 3D, commit `c050aa7b1bc56ceed668199b01ea017341928d7b`, file `anatomy-female-decoded.glb`, CC BY 4.0. Preserve attribution in `ATTRIBUTION.md`.

The reference import audit records 40 connected components using shared geometric edges at a world-space endpoint tolerance of `1e-6`. The inventory is descriptive only. Cleanup is performed only on a derived review/export copy; the upstream source is not modified.

## Protected AutoMindAI assets

The MHR 126-bone skeleton, its hierarchy, bind pose, skin weights, existing facial rig and runtime components are out of scope and must remain unchanged. No 66-bone legacy rig substitution, automatic skin-weight transfer, mesh welding, or skull/jaw binding is permitted before reviewed anatomical landmarks and neutral pose are approved.
