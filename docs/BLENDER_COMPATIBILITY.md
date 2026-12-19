# Blender compatibility policy

## Version targets

The Blender pipeline is tested independently from Unreal Engine compatibility. The compatibility matrix is:

| Version | Role | Policy |
|---|---|---|
| 4.2.23 | Legacy baseline | Retained for reproducibility; official stable build `d0cbe84903e8` |
| 4.5.18 LTS | Maintained LTS baseline | Official stable build `4b433dc91dcc`; promote only after its CI matrix job passes |
| 5.2.6 LTS | Current LTS target | Official stable build `7ff2de0bb2c1`; preferred production target after its CI matrix job passes |
| 5.3.1 | Latest stable target (19 Dec 2026) | Official stable build `6dba84d904e6`; promote to default only after the full MHR CI job passes |

Blender 5.3 was released on 10 November 2026; stable build 5.3.1 is published by the official Blender build server. Blender 5.2.6 LTS and 4.5.18 LTS are also pinned to their current official stable builds. Blender 5.2.6 LTS was released on 15 December 2026. See the [official Blender release notes](https://www.blender.org/download/releases/) and [Blender project milestones](https://projects.blender.org/blender/blender/milestones).

## Validation contract

The `.github/workflows/blender-multi-version-compatibility.yml` workflow downloads the exact official stable builds from Blender's build server, pins each build revision, verifies its published SHA-256 file, and runs the same MHR pipeline on all four versions. It verifies official MHR asset checksums, imports all seven LODs, checks native hierarchy consistency, exports the canonical 126-bone rig, compares source/export geometry and skin-weight correspondence, and validates GLB skin/morph data.

A version is supported only after its own matrix job succeeds. A download or Blender version banner alone is not a compatibility result. The current workflow definition establishes test targets; it does not pre-empt CI results.

## Protected avatar data

The Blender upgrade must not rebuild or rename the MHR-126 skeleton, alter the source bind pose, regenerate or transfer Skin Weights, change body geometry, or replace the facial animation system. Tests operate on disposable imports and generated outputs. The original official FBX files remain checksum-verified inputs.

## Add-ons and extensions

Blender core compatibility does not automatically prove compatibility of third-party add-ons, including MetaHuman import/export and RigLogic integrations. Each add-on must be checked against its own supported Blender versions and license before enabling it in the production pipeline.

## Promotion rule

Keep the Blender 4.2.23 legacy baseline until the new matrix is green. Do not remove the old baseline or promote 5.3.1 to the sole production version until its import/export, weight-correspondence, and artifact checks pass.
