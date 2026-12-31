# 3D avatar mainline gap remediation — 2026-12-21

## Scope and evidence

This change is based on the `main` source snapshot `9d82033be62355c8aa38cd4e7f365326245195ca`.
It corrects a documentation defect in the native MHR expression transport description and records the remaining production blockers without fabricating licensed character assets or changing the canonical rig.

## Confirmed implementation already present

- The MHR native face contract contains 72 signed coefficients in [-1, 1], mapped to `shape_45` through `shape_116`.
- The Unreal face runtime accepts the 72-value native MHR input separately from normalized semantic morph channels.
- The MHR expression bridge has separate output paths for generic avatar morph targets and MetaHuman face curves.
- The MetaHuman curve path supports inventory preflight against the actual supplied rig.
- The muscle binding registry is intentionally coarse proxy metadata and explicitly cannot drive production deformation.
- The production-readiness validator fails closed when renderer source assets or visual approvals are absent.

## Correction made

`Unreal/AutoMindAICompanion/README.md` previously described native MHR coefficients as clamped to [0, 1]. That was inconsistent with the native MHR catalog and runtime contract. The README now correctly states that the native signed range [-1, 1] is preserved. Normalized semantic morph channels remain a separate [0, 1] contract.

## Remaining blockers — not safe to fabricate in source code

1. **Licensed production character assets are absent.** `assets/avatar_identity_profile.json` has null source assets for both MetaHuman and custom renderers. No authorized MetaHuman project or finished custom production character is present in this mainline snapshot.
2. **Historical MHR FBX intake note — superseded.** `Unreal/AutoMindAICompanion/Content/Characters/MHR/README.md` expects original `lod0.fbx` through `lod6.fbx`. Do not generate substitutes or rewrite their rig data.
3. **Actual imported scene validation is pending.** The 126-bone contract and static tests do not prove a real imported scene has the correct hierarchy, bind pose, mesh binding, or deformation.
4. **Skin-weight deformation review is pending.** Preserve original weights; validate every production mesh and LOD in the source DCC and target runtime before changing any weights.
5. **Face target validation is pending on the actual mesh.** The 72 native coefficients and 117 source shape-key inventory are contracts, not proof that every imported target deforms correctly.
6. **Photorealistic materials and grooming are not production-approved.** Skin SSS/roughness, eye optics, teeth/oral cavity, hair groom, clothing and logo need to be present in a licensed asset and visually reviewed under controlled lighting.
7. **Muscle/tendon deformation remains disabled.** The 26 MHR entries are coarse segment proxies, not validated origin/insertion landmarks or volumetric anatomy. Do not enable deformation until landmark and collision/pose validation are complete.
8. **Runtime acceptance is incomplete.** IPC and source-level contracts do not prove real-time animation quality, lip sync, GPU stability, recovery, or visual identity consistency.

## Required order to close the blockers

1. Intake the seven original licensed MHR LOD FBXs and their license/attribution records; verify SHA-256 before processing.
2. Run read-only FBX, hierarchy, bind-pose, morph inventory and Skin Weight audits. Keep the MHR-126 source rig immutable.
3. Import into the target Unreal version and compare the resulting skeleton, mesh binding, morph inventory and LODs against the source audit.
4. Obtain or create a licensed production MetaHuman/custom character using the canonical identity profile; record asset provenance and redistribution rights.
5. Validate face controls and visemes on the real mesh, then validate skin, eyes, hair, oral geometry and clothing in neutral and expression poses.
6. Keep muscle/tendon deformation disabled until measured surface landmarks, attachment geometry and pose tests pass.
7. Run native editor/runtime, performance and visual acceptance on supported Windows/GPU hardware. Record skipped tests explicitly; do not convert skipped checks into passes.

## Preservation invariants

- Do not replace or rename the canonical MHR-126 skeleton.
- Do not transfer weights between incompatible rigs automatically.
- Do not modify source FBX/BLEND/GLB assets during read-only audits.
- Keep the 66-bone rig in Legacy/Backup only.
- Keep the existing face animation, face-curve and MHR expression components; use their existing single-writer paths.
- Keep production muscle/tendon deformation disabled until evidence supports enabling it.

## Verification status

- Source-level change: README range description corrected.
- Asset intake, Blender/Unreal scene import, visual review and hardware runtime: not performed by this documentation-only remediation.
- Unreal Editor/runtime: `SKIPPED` as instructed.
- No claim is made that the 3D avatar is production-ready.
