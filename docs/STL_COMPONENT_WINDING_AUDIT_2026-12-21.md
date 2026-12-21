# AutoMindAI — detailed STL component and winding audit
Date: 2026-12-21

## Scope and preservation
Performed a second, read-only geometry audit of all 128 STL files in `Final 3D STL Models-stl (1).zip`.
Every source STL SHA-256 was compared against the prior 128-file audit CSV: **128/128 exact matches**.
The analysis uses an in-memory copy and exact coordinate welding only. No source STL, skull, jaw, MHR-126 skeleton, Skin Weights, or runtime asset was modified.

## Results
- STL files inspected: **128**
- Non-watertight meshes: **0**
- Winding-inconsistent meshes: **1**
- Meshes with multiple connected components: **3**
- Disconnected micro-shell candidates: **10**
- Source SHA-256 mismatches against previous audit: **0**

A topology pass is not an anatomical validation. STL does not encode units or a coordinate frame; these remain unconfirmed.

## Findings requiring review
### 1. Left acetabular cartilage
`Left/VHF_Left_Cartilage_PelvisAcetabulum_smooth.stl`
- 45,930 faces; 22,967 exact-welded vertices.
- Watertight: yes; winding consistency: no.
- 3 same-direction shared edges among 68,895 adjacent face pairs.
- Affected local face indices: 9020, 9021, 9023, 9103.
- Not repaired. Preserve original and inspect visually before any normal correction.

### 2. Left phalanges
`Left/VHF_Left_Bone_Phalanges_smooth.stl`
- 34,940 faces; main closed component: 34,932 faces.
- Four detached 2-face shells; no deletion made.

### 3. Left talus cartilage
`Left/VHF_Left_Cartilage_Talus_smooth.stl`
- 39,988 faces; main component: 39,966 faces.
- Four detached shells with 2, 4, 8 and 8 faces; no deletion made.

### 4. Right talus bone
`Right/VHF_Right_Bone_Talus_smooth.stl`
- 10,676 faces; main component: 10,672 faces.
- Two detached 2-face shells; no deletion made.

## Implementation and validation
Added a deterministic read-only component/winding diagnostic and three regression tests. The full per-mesh JSON audit is retained in the delivered recovery ZIP; this PR carries the reproducible generator and compact result summary, not the 197 KB per-mesh payload.
- Focused tests: **3 passed**.
- Full Python suite from the recovery worktree: previously recorded **316 passed, 46 subtests passed**; not rerun for this PR preparation.
- C++/CTest: not rerun; no C++ or CMake input changed. Previous recorded result: 85/85.
- Blender runtime: **SKIPPED** (not available).
- Unreal Engine 5.6 Editor/runtime: **SKIPPED** as instructed.
- Real hardware validation: **NOT RUN**.

## Decision
Do not auto-repair acetabular cartilage winding or delete detached shells. Next safe step is visual inspection in Blender and verification of source coordinate conventions and units. Only after that should anatomical registration or MHR binding be considered.
