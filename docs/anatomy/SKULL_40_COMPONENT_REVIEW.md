# Skull 40-component anatomical review

## Review result

The six-view Blender render supports **six provisional component identifications**. This is the complete evidence-backed classification from the currently available render; it is not a declaration that all skull bones have been identified.

| Component ID | Candidate anatomical identity | Confidence | Status |
|---:|---|---|---|
| 1 | Frontal bone | High | Provisional |
| 2 | Occipital bone | High | Provisional |
| 3 | Parietal bone, side pending | High | Provisional |
| 4 | Parietal bone, side pending | High | Provisional |
| 8 | Temporal bone / temporal-region component, side pending | Medium | Provisional |
| 10 | Temporal bone / temporal-region component, side pending | Medium | Provisional |
| 5–7, 9, 11–40 | Not assigned | — | Unclassified |

The frontal and occipital plates are recognizable by their position and cranial-vault morphology. Components 3 and 4 form the paired superior-lateral vault plates separated by the sagittal boundary. Components 8 and 10 occupy paired lateral inferior cranial regions; their exact anatomical extent needs confirmation against the original source scene. Left/right labels are intentionally withheld because the source coordinate-axis orientation has not yet been validated.

## Important interpretation

The 40 entries are **connected mesh islands**, not 40 anatomical bones. One anatomical bone may be represented by multiple disconnected islands, and some small islands may be fragments or modelling artifacts. Component color and size are indexing aids, not proof of anatomical identity.

Component IDs in the six-view render are one-based. The palette uses hue = `((component_id - 1) * 0.618033988749895) mod 1`, HSV saturation 0.72 and value 0.92. The full component measurements and evidence are recorded in [skull-component-inventory.json](skull-component-inventory.json).

## Source and geometry audit

Source: Open Anatomy 3D, commit `c050aa7b1bc56ceed668199b01ea017341928d7b`, file `anatomy-female-decoded.glb`, CC BY 4.0. Preserve the attribution in `ATTRIBUTION.md`.

Blender workflow artifact: run #41, artifact `16894955603`. The derived skull mesh report records 19,941 vertices, 26,372 faces and 40 connected components using shared geometric edges at a world-space endpoint tolerance of `1e-6`. The derived cleanup report records 27 duplicate faces and 38 degenerate faces removed from the review/export copy only. The source asset is not modified.

No component has been deleted, welded, moved, remeshed or reweighted. The original source hash remains recorded in the inventory.

## Required evidence before final anatomical acceptance

1. Confirm source-scene forward/up axes and anatomical left/right using known landmarks.
2. Inspect each component in Blender with component IDs visible, including isolated and exploded views.
3. Match the cranial vault, temporal regions, sphenoid, ethmoid, zygomatic, maxilla, nasal, lacrimal, palatine, vomer, mandible and other present structures against trusted anatomical references.
4. For every island, record anatomical identity or a documented fragment/artifact disposition, evidence view, confidence and reviewer.
5. Check topology: unexplained degenerate/duplicate faces, holes, self-intersections, non-manifold edges and disconnected islands. Expected sutures and separate bones must be documented, not forcibly welded.
6. Verify GLB/FBX export round-trip for component count, bounds, orientation, scale and geometry.
7. Perform native Unreal Engine 5.6 import and inspect in the actual UE 5.6 editor on a configured Windows runner. Generic FBX parsing is not a substitute.
8. Preserve CC BY 4.0 attribution and source hash.

Until these gates pass, the complete skull asset remains `REVIEW_REQUIRED`. The six candidate identifications above must not be represented as final clinical/anatomical validation.

## Protected AutoMindAI assets

The MHR 126-bone skeleton, its hierarchy, bind pose, skin weights, existing facial rig and runtime components are out of scope and must remain unchanged. No 66-bone legacy rig substitution or automatic skin-weight transfer is permitted.
