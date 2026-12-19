# Blender compatibility policy

## Version targets

The Blender pipeline is tested independently from Unreal Engine compatibility. The compatibility matrix is:

| Version | Role | Policy |
|---|---|---|
| 4.2.23 | Legacy baseline | Retained for reproducibility of earlier anatomy and MHR audit artifacts |
| 4.5.17 LTS | Maintained LTS baseline | Backward compatibility target; promote only after its CI matrix job passes |\n| 5.2.6 LTS | Current LTS target | Preferred stable production target after its CI matrix job passes |
| 5.3.1 | Latest stable target (18 Dec 2026) | Current feature target; promote to default only after the full MHR CI job passes |

Blender 5.3 was released on 10 November 2026; corrective release 5.3.1 followed on 8 December 2026. Blender 5.2.6 LTS was released on 15 December 2026. See the [official Blender release notes](https://www.blender.org/download/releases/) and [Blender project milestones](https://projects.blender.org/blender/blender/milestones).

## Validation contract

The `.github/workflows/blender-multi-version-compatibility.yml` workflow runs the same MHR pipeline on all four versions. It verifies official MHR asset checksums, imports all seven LODs, checks native hierarchy consistency, exports the canonical 126-bone rig, compares source/export geometry and skin-weight correspondence, and validates GLB skin/morph data.

A version is supported only after its own matrix job succeeds. A download or Blender version banner alone is not a compatibility result. The current workflow definition establishes test targets; it does not pre-empt CI results.

## Protected avatar data

The Blender upgrade must not rebuild or rename the MHR-126 skeleton, alter the source bind pose, regenerate or transfer Skin Weights, change body geometry, or replace the facial animation system. Tests operate on disposable imports and generated outputs. The original official FBX files remain checksum-verified inputs.

## Add-ons and extensions

Blender core compatibility does not automatically prove compatibility of third-party add-ons, including MetaHuman import/export and RigLogic integrations. Each add-on must be checked against its own supported Blender versions and license before enabling it in the production pipeline.

## Promotion rule

Keep the Blender 4.2.23 legacy baseline until the new matrix is green. Do not remove the old baseline or promote 5.3.1 to the sole production version until its import/export, weight-correspondence, and artifact checks pass.
