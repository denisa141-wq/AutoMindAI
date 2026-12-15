# Skull 40-component anatomical review

## Current evidence

Source: Open Anatomy 3D, commit `c050aa7b1bc56ceed668199b01ea017341928d7b`, file `anatomy-female-decoded.glb`, CC BY 4.0. Preserve the attribution in `ATTRIBUTION.md`.

Blender workflow artifact: run #41, artifact `16894955603`. The derived skull mesh report records 19,941 vertices, 26,372 faces and 40 connected components using shared geometric edges at a world-space endpoint tolerance of `1e-6`. The derived cleanup report records 27 duplicate faces and 38 degenerate faces removed from the review/export copy only. The source asset is not modified.

The machine-readable measurements for all 40 components are in [skull-component-inventory.json](skull-component-inventory.json).

## Classification status

All 40 entries deliberately remain `UNCLASSIFIED`. Component size, centroid and color are evidence for locating a mesh island, not sufficient evidence for naming a bone or deciding that an island is noise. The six-view render is a diagnostic visualization, not an anatomical atlas or a clinical reference.

For each component, an anatomy reviewer must record:
- anatomical name and side, only when supported by a trusted anatomical reference;
- view(s) used to identify it and a screenshot/landmark reference;
- whether it is an intended separate bone, an expected seam, a disconnected fragment, or an artifact;
- disposition: preserve, repair in a derived copy, or reject, with rationale;
- reviewer and review date.

Do not delete, weld, move, remesh, smooth, fill, or reweight components as part of this inventory. Any proposed geometry correction must be a separate derived asset with before/after validation and source hash preservation.

## Required acceptance gates

1. **Component identity:** all 40 components have evidence-backed anatomical labels or a documented non-anatomical/artifact disposition. No component is silently discarded.
2. **Anatomical morphology:** frontal, posterior, left, right, superior and inferior views are checked against trusted references; cranial vault, facial skeleton, orbits, nasal region, temporal region, occipital region, skull base and mandible are reviewed where present.
3. **Topology:** zero unexplained degenerate/duplicate faces, holes, self-intersections, non-manifold edges or disconnected islands. Expected anatomical sutures and separate bones must be documented rather than forcibly welded.
4. **Export round trip:** GLB and FBX preserve component count, bounds, orientation, scale and geometry within documented tolerances.
5. **Native UE 5.6 import:** import and inspect in the actual Unreal Engine 5.6 editor on a configured Windows runner. Generic FBX parsing is not a substitute.
6. **Provenance/licensing:** CC BY 4.0 attribution and source hash remain recorded.

Until all gates pass, retain `REVIEW_REQUIRED`.

## Protected AutoMindAI assets

The MHR 126-bone skeleton, its hierarchy, bind pose, skin weights, existing facial rig and runtime components are out of scope and must remain unchanged. No 66-bone legacy rig substitution or automatic skin-weight transfer is permitted.
