# MetaHuman and 3D Anatomy Reference Sources

Status: research/reference register. These sources are candidates for evaluation, not approved runtime dependencies and not evidence that integration is complete.

## Realistic digital human and Unreal Engine

- Epic Games MetaHuman documentation: https://dev.epicgames.com/documentation/en-us/metahuman
  - Candidate for a photorealistic character pipeline and Unreal Engine integration.
  - Before use, verify current Unreal Engine version requirements, MetaHuman licensing, runtime redistribution terms, and the licenses for each character asset and plugin.
- YouTube tutorial search for “Как Создать Реалистичного Metahuman Part 1” (REC FOX): https://www.youtube.com/results?search_query=%D0%9A%D0%B0%D0%BA+%D0%A1%D0%BE%D0%B7%D0%B4%D0%B0%D1%82%D1%8C+%D0%A0%D0%B5%D0%B0%D0%BB%D0%B8%D1%81%D1%82%D0%B8%D1%87%D0%BD%D0%BE%D0%B3%D0%BE+Metahuman+Part+1
  - Learning material only; tutorial availability and version compatibility may change.
- Skillbox overview/search: https://skillbox.ru/
  - Secondary introductory material; locate the current MetaHuman Creator article and verify technical details against Epic's official documentation.
- Habr MetaHuman Creator search: https://habr.com/ru/search/?q=MetaHuman%20Creator
  - Community/industry discussion and examples; use as secondary reading, not as authoritative technical or licensing documentation.

## Anatomy and biomechanics

- Z-Anatomy human anatomy models: https://github.com/Z-Anatomy/Models-of-human-anatomy
  - Candidate source for bones, muscles, ligaments and other anatomical meshes. The project's published human model is male, so adapting it to the AutoMindAI female character would require careful proportion fitting and validation.
  - The Z-Anatomy project identifies CC BY-SA 4.0 for its content. Verify the exact license and attribution/share-alike obligations for every asset/version and check any third-party components separately before importing or distributing derivatives.
  - Existing AutoMindAI skeleton, muscles and connective-tissue assets must be preserved. Do not replace them without a compatibility review and explicit decision.
- OpenSim: https://github.com/opensim-org/opensim-core
  - Candidate biomechanics and musculoskeletal simulation toolkit. It is not a ready-made Unreal visual anatomy system.
  - Evaluate its license, data formats, performance and integration boundary before adoption.
- MPFB2 (MakeHuman character generator for Blender): https://github.com/makehumancommunity/mpfb2
  - Candidate for generating and adjusting a base human character through Blender workflows. The MPFB2 project is GPL-3.0-or-later; verify compatibility before incorporating its code. Character asset packs and other content require separate license checks.
  - Current installation and compatibility documentation: https://static.makehumancommunity.org/mpfb/docs/getting_started.html

## Concrete free anatomy asset candidates (research leads; verification pending)

The following leads were supplied for evaluation as a practical asset shortlist. Availability, exact file contents, license text and redistribution rights must be rechecked on the upstream pages before any download or use. Quantities and license descriptions below are provisional research notes, not independently certified facts.

### 1. Visible Human Female — SimTK / University of Denver

- SimTK search lead for “3d-vh-geometry”: https://simtk.org/search/?type_of_search=group&words=3d-vh-geometry
- University of Denver Digital Commons: https://digitalcommons.du.edu/
- Reported contents: approximately 260 separate geometries, including muscles, bones, cartilage, ligaments and adipose tissue, based on NIH Visible Human Project material.
- Reported publication/attribution: Andreassen et al. (2023), Scientific Data.
- Reported license: CC BY 4.0. Confirm the exact license attached to the downloadable geometry files, attribution wording, and whether all included components share that license.
- Intended use: potentially the closest source for female-specific anatomical meshes. These are static meshes, not a fully rigged animated character; fitting, rigging, scale/orientation normalization and validation would be required.

### 2. Z-Anatomy

- Human anatomy models: https://github.com/Z-Anatomy/Models-of-human-anatomy
- Candidate Blender/FBX workflow; inspect the repository's PC-Version branch and current release for actual export files.
- Reported license: CC BY-SA 4.0. Verify the exact asset-level license and share-alike implications before distributing modified meshes or incorporating them into a commercial product.
- Limitation: the available base model may be male; adapting it to a female body requires more than simple scaling if anatomical accuracy is important.

### 3. Visible Human Female — lower extremity

- Use the same SimTK / University of Denver research lead above; locate the lower-extremity dataset and verify its own download and license metadata.
- Reported scope: pelvis-to-foot muscles, bones, cartilage and ligaments.
- Potential use: focused prototype for leg anatomy and gait-related visualization. It is not a complete-body substitute.

### 4. Base body meshes

- MPFB2: https://github.com/makehumancommunity/mpfb2
- Documentation: https://static.makehumancommunity.org/mpfb/docs/getting_started.html
- Candidate for generating a female outer-body mesh. It does not provide the internal anatomy described above.
- Verify code license, base mesh license, and each separately downloaded asset pack independently.
- Additional lead supplied: “biomechanical-basemesh” (GitHub). Repository identity and license have not yet been confirmed; do not download or use until the exact upstream repository and license are identified.

### 5. Sketchfab model leads — license and identity not yet verified

- “Male and Female Basemeshes” — creator reported as ronildo.facanha.
- “female muscle human body” — creator reported as Ren.
- Search pages: https://sketchfab.com/search?type=models&q=Male%20and%20Female%20Basemeshes and https://sketchfab.com/search?type=models&q=female%20muscle%20human%20body
- These are discovery leads only. Locate the exact model pages and inspect each model's license, downloadable formats, attribution requirements, commercial-use permissions and derivative-work restrictions. Do not assume CC0 or CC BY.

### 6. Ecorche model leads

- “Stylized Female Anatomy Ecorche” — reported on BlendAtlas / Cubebrush.
- These are external-muscle visualization leads, not complete internal anatomy systems. Commercial-use and redistribution restrictions may apply; inspect the exact seller license and whether the license permits use in a shipped UE5 application.
- Do not redistribute source model files unless the license explicitly permits it.

## Unreal Engine deformation and animation

- Unreal Engine ML Deformer documentation: https://dev.epicgames.com/documentation/en-us/unreal-engine/ml-deformer-in-unreal-engine
  - Candidate for learned mesh deformation based on training examples.
- Unreal Engine Pose Driver documentation: https://dev.epicgames.com/documentation/en-us/unreal-engine/pose-driver-in-unreal-engine
  - Candidate for pose-dependent corrective deformation.
- Skeletal pose synchronization (for example, Leader Pose/SetLeaderPoseComponent) can synchronize animation between components, but does not by itself simulate muscle contraction or realistic skin deformation. Muscle bulging and layered anatomy require additional deformation data/logic and validation.

## AutoMindAI integration rules

1. Preserve the existing skeleton, muscle geometry, connective-tissue geometry, rig and Qt/C++20 core.
2. Treat MetaHuman as a candidate rendering/character pipeline, not a replacement for AutoMindAI's existing anatomy.
3. Treat Z-Anatomy and MPFB2 as optional asset-generation/reference sources. Audit each asset's license and topology before use.
4. Evaluate OpenSim separately for biomechanical simulation; do not introduce it into the runtime until a concrete requirement and performance budget exist.
5. Prototype import and retargeting on a separate test character first. Do not modify the production character or canonical rig during the prototype.
6. Keep the renderer isolated from ECU/Flash/EEPROM data. The renderer should receive only the animation and presentation data needed to display the avatar.
7. Record source URL, exact version/commit, asset-level license, attribution requirements, modifications and SHA-256 for every imported asset.
8. Do not claim a source has been integrated until its files are actually imported, validated and tested.

## Practical evaluation order

1. First inspect Visible Human Female geometry and its exact CC BY 4.0 license; it is the leading candidate for female-specific anatomical meshes.
2. In parallel, retain Z-Anatomy as a secondary source and compare anatomical coverage, topology and license obligations.
3. Generate or select an outer female body mesh with MPFB2 or another verified source.
4. Test-fit a small anatomical subset (for example, pelvis and one leg) against a disposable test skeleton before attempting a full-body import.
5. Keep AutoMindAI's existing skeleton, muscles and connective-tissue geometry unchanged during this evaluation.
6. Build a source manifest per downloaded asset: upstream URL, exact version/commit, filename, license file or page, attribution text, modification record and SHA-256.
7. Do not import assets into the production character or merge runtime changes until geometry, rig compatibility, licensing and performance are reviewed.

## Validation checklist before adoption

- Confirm current upstream repository and release/commit.
- Read the license at the exact revision and inspect licenses for models, textures, animations, plugins and sample content individually.
- Confirm skeleton hierarchy, units, axis conventions, bind pose, skin weights and morph/shape-key names.
- Test retargeting and deformation on a disposable test asset.
- Validate missing/duplicate morph handling and named-channel mapping.
- Measure CPU/GPU/VRAM usage and define a fallback that retains a realistic portrait/chat rather than switching to a cartoon avatar.
- Document the result and obtain review before merging runtime changes.

This register records research leads. It does not certify the legal status, anatomical accuracy, visual quality, or production readiness of any third-party source.
