# Blender compatibility policy

## Version targets

The Blender pipeline is tested independently from Unreal Engine compatibility. The compatibility matrix is:

| Version | Role | Policy |
|---|---|---|
| 4.2.23 | Legacy baseline | Retained for reproducibility; official stable build `d0cbe84903e8` |
| 4.5.18 LTS | Secondary maintained LTS fallback | Official stable build `4b433dc91dcc`; retained for fallback and regression checks |
| 5.2.6 LTS | Secondary maintained LTS fallback | Official stable build `7ff2de0bb2c1`; retained for fallback and regression checks |
| 5.3.1 | **Primary production default** | Official stable build `6dba84d904e6`; primary version after successful full MHR CI validation |

Blender 5.3 was released on 10 November 2026; stable build 5.3.1 is published by the official Blender build server. Blender 5.2.6 LTS and 4.5.18 LTS are also pinned to their current official stable builds. Blender 5.2.6 LTS was released on 15 December 2026. See the [official Blender release notes](https://www.blender.org/download/releases/) and [Blender project milestones](https://projects.blender.org/blender/blender/milestones).

## Validation contract

The `.github/workflows/blender-multi-version-compatibility.yml` workflow downloads the exact official stable builds from Blender's build server, pins each build revision, verifies its published SHA-256 file, and runs the same MHR pipeline on all four versions. It verifies official MHR asset checksums, imports all seven LODs, checks native hierarchy consistency, exports the canonical 126-bone rig, compares source/export geometry and skin-weight correspondence, and validates GLB skin/morph data.

A version is supported only after its own matrix job succeeds. A download or Blender version banner alone is not a compatibility result. The current workflow definition establishes test targets; it does not pre-empt CI results.

## Protected avatar data

The Blender upgrade must not rebuild or rename the MHR-126 skeleton, alter the source bind pose, regenerate or transfer Skin Weights, change body geometry, or replace the facial animation system. Tests operate on disposable imports and generated outputs. The original official FBX files remain checksum-verified inputs.

## Add-ons and extensions

Blender core compatibility does not automatically prove compatibility of third-party add-ons, including MetaHuman import/export and RigLogic integrations. Each add-on must be checked against its own supported Blender versions and license before enabling it in the production pipeline.

## Production default

Blender 5.3.1 is the primary production version for AutoMindAI. Its full MHR CI matrix has passed, including official build SHA-256 verification, import of all seven MHR LODs, canonical 126-bone rig export, source/export geometry and skin-weight correspondence, and GLB skin/morph validation. Blender 5.2.6 LTS and 4.5.18 LTS remain secondary compatibility/fallback targets; Blender 4.2.23 remains a legacy reproducibility baseline. Keep all matrix jobs enabled so future changes are checked against every supported version.
