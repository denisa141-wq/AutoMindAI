# Blender compatibility and production policy

## Production default

**Blender 5.3.1 is the primary production version for AutoMindAI.** New Blender pipeline work, automated MHR imports/exports, and production scene validation must target this pinned stable build unless a task explicitly requires a compatibility check.

The production build is pinned to Blender stable build reference `v53.6dba84d904e6`. CI downloads the exact build from the official Blender build CDN and verifies its published SHA-256 checksum before execution. This avoids relying on version-only archive URLs that may return HTTP 403 or point to a different build.

## Compatibility matrix

| Version | Role | Policy |
|---|---|---|
| 5.3.1 | Production default | Required primary pipeline validation |
| 5.2.6 LTS | Maintained LTS compatibility | Required compatibility validation |
| 4.5.18 LTS | Maintained LTS compatibility | Required compatibility validation |
| 4.2.23 | Legacy baseline (EOL) | Retained for reproducibility and regression detection; not a production target |

The workflow pins each stable build by its official Blender build reference. Version labels alone are not considered sufficient provenance.

## Validation contract

The `.github/workflows/blender-multi-version-compatibility.yml` workflow runs the same MHR pipeline on every matrix version. It verifies official MHR asset checksums, imports all seven LODs, checks native hierarchy consistency, exports the canonical 126-bone rig, compares source/export geometry and skin-weight correspondence, and validates GLB skin/morph data.

The 5.3.1 production designation is the project default. Production sign-off remains conditional on its own full MHR CI job passing. A successful download or Blender version banner alone is not a compatibility result.

## Protected avatar data

The Blender upgrade must not rebuild or rename the MHR-126 skeleton, alter the source bind pose, regenerate or transfer Skin Weights, change body geometry, or replace the facial animation system. Tests operate on disposable imports and generated outputs. The original official FBX files remain checksum-verified inputs.

## Add-ons and extensions

Blender core compatibility does not automatically prove compatibility of third-party add-ons, including MetaHuman import/export and RigLogic integrations. Each add-on must be checked against its own supported Blender versions and license before enabling it in the production pipeline.

## Promotion and rollback

Use Blender 5.3.1 as the default production runtime after the pinned CI job is green. Keep 5.2.6 and 4.5.18 compatibility jobs available. Retain the 4.2.23 legacy baseline until the project explicitly retires the corresponding historical artifacts. If 5.3.1 fails a protected MHR validation, stop promotion and diagnose the disposable test output; do not modify source avatar assets to make the test pass.
