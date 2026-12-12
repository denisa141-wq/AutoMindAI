# MetaHuman and 3D Anatomy Reference Sources

Status: research/reference register. These sources are candidates for evaluation, not approved runtime dependencies and not evidence that integration is complete.

## Realistic digital human and Unreal Engine

- Epic Games MetaHuman documentation: https://dev.epicgames.com/documentation/en-us/metahuman
  - Candidate for a photorealistic character pipeline and Unreal Engine integration.
  - Before use, verify the current Unreal Engine version requirements, MetaHuman licensing, runtime redistribution terms, and the licenses for each character asset and plugin.
- YouTube tutorial: “Как Создать Реалистичного Metahuman Part 1” (REC FOX): https://www.youtube.com/results?search_query=%D0%9A%D0%B0%D0%BA+%D0%A1%D0%BE%D0%B7%D0%B4%D0%B0%D1%82%D1%8C+%D0%A0%D0%B5%D0%B0%D0%BB%D0%B8%D1%81%D1%82%D0%B8%D1%87%D0%BD%D0%BE%D0%B3%D0%BE+Metahuman+Part+1
  - Learning material only; tutorial availability and version compatibility may change.
- Skillbox overview: https://skillbox.ru/media/design/metahuman-creator/
  - Introductory overview of MetaHuman Creator; verify current UI and feature details against Epic's official documentation.
- Habr article: https://habr.com/ru/search/?q=MetaHuman%20Creator
  - Community/industry discussion and examples; use as secondary reading, not as authoritative technical or licensing documentation.

## Anatomy and biomechanics

- Z-Anatomy project: https://github.com/Z-Anatomy/ anatomically detailed open 3D anatomy atlas.
  - Candidate source for bones, muscles, ligaments and other anatomical meshes.
  - Reported project licensing includes CC BY-SA 4.0; verify the exact license and attribution/share-alike obligations for every asset/version before importing or distributing derivatives.
  - Existing AutoMindAI skeleton, muscles and connective-tissue assets must be preserved. Do not replace them without a compatibility review and explicit decision.
- OpenSim: https://github.com/opensim-org/opensim-core
  - Candidate biomechanics and musculoskeletal simulation toolkit. It is not a ready-made Unreal visual anatomy system.
  - Evaluate its license, data formats, performance and integration boundary before adoption.
- MakeHuman / MPFB2: https://github.com/makehumancommunity
  - Candidate for generating and adjusting a base human character through Blender workflows.
  - Verify the application, add-ons, base assets and downloaded asset packs separately; do not assume one license covers all content.

## Unreal Engine deformation and animation

- Unreal Engine ML Deformer documentation: https://dev.epicgames.com/documentation/en-us/unreal-engine/ml-deformer-in-unreal-engine
  - Candidate for learned mesh deformation based on training examples.
- Unreal Engine Pose Driver documentation: https://dev.epicgames.com/documentation/en-us/unreal-engine/pose-driver-in-unreal-engine
  - Candidate for pose-dependent corrective deformation.
- Skeletal pose synchronization (for example, Leader Pose) can synchronize animation between components, but does not by itself simulate muscle contraction or realistic skin deformation. Muscle bulging and layered anatomy require additional deformation data/logic and validation.

## AutoMindAI integration rules

1. Preserve the existing skeleton, muscle geometry, connective-tissue geometry, rig and Qt/C++20 core.
2. Treat MetaHuman as a candidate rendering/character pipeline, not a replacement for AutoMindAI's existing anatomy.
3. Treat Z-Anatomy and MakeHuman/MPFB2 as optional asset-generation/reference sources. Audit each asset's license and topology before use.
4. Evaluate OpenSim separately for biomechanical simulation; do not introduce it into the runtime until a concrete requirement and performance budget exist.
5. Prototype import and retargeting on a separate test character first. Do not modify the production character or canonical rig during the prototype.
6. Keep the renderer isolated from ECU/Flash/EEPROM data. The renderer should receive only the animation and presentation data needed to display the avatar.
7. Record source URL, exact version/commit, asset-level license, attribution requirements, modifications and SHA-256 for every imported asset.
8. Do not claim a source has been integrated until its files are actually imported, validated and tested.

## Validation checklist before adoption

- Confirm current upstream repository and release/commit.
- Read the license at the exact revision and inspect licenses for models, textures, animations, plugins and sample content individually.
- Confirm skeleton hierarchy, units, axis conventions, bind pose, skin weights and morph/shape-key names.
- Test retargeting and deformation on a disposable test asset.
- Validate missing/duplicate morph handling and named-channel mapping.
- Measure CPU/GPU/VRAM usage and define a fallback that retains a realistic portrait/chat rather than switching to a cartoon avatar.
- Document the result and obtain review before merging runtime changes.

This register records research leads. It does not certify the legal status, anatomical accuracy, visual quality, or production readiness of any third-party source.
