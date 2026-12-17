# Skull reference import plan — AutoMindAI

Status: User approved proceeding toward skeleton integration. STL integrity/topology audit passed; coordinate-frame, anatomical-landmark, source-derivative and license review remain required before placement.

## Scope

Add a separate cranial/facial skeleton reference without replacing the Meta MHR v1.0.1 LOD0 head mesh or changing its 126-joint rig.

The user supplied two STL files directly in this conversation:
- `SKULL_CRANIAL_MAXILLA.stl` — reported size 41,478,484 bytes.
- `SKULL_MANDIBLE.stl` — reported size 3,785,484 bytes.

Пользователь указал источник моделей: Visible Human. Точная коллекция/серия Visible Human, донор, способ получения STL и версия исходных данных пока не установлены. Оба STL-файла получены и проверены 2026-12-15. Оба файла — бинарные STL Rhino; размеры и SHA-256 зафиксированы в `assets/skull_reference_stl_audit.v1.json`. Топология обеих сеток прошла первичную проверку. Точное анатомическое покрытие первого меша по-прежнему не подтверждено только его именем; необходима проверка ориентиров и поверхностей.

## Reference organization

Create a separate Blender collection:

`REFERENCE_EXTERNAL_ANATOMY/USER_SKULL_PENDING`

Keep the two source files as separate source objects. Do not merge the mandible into the cranium. Keep the original source meshes immutable; use disposable duplicates for any display transforms.

Suggested semantic labels, pending mesh inspection:
- `SKULL_CRANIAL_MAXILLA` — черепная коробка и верхнечелюстная область (состав меша не подтверждён).
- `SKULL_MANDIBLE` — нижняя челюсть / Mandibula (состав меша не подтверждён).

## Required validation before Blender placement

1. Obtain the exact two source files and verify archive/file integrity and SHA-256.
2. Identify STL encoding (binary or ASCII), triangle count, vertex bounds, finite coordinates, degenerate triangles, duplicate facets and watertightness.
3. Establish linear units, axis orientation, handedness and origin from source documentation or accompanying metadata. Do not infer these from visual appearance.
4. Measure dimensions in source units and only then convert to millimetres.
5. Inspect anatomical completeness and landmarks: glabella, nasion, bregma, vertex, opisthocranion, bilateral zygion, orbitale, porion, gonion, menton, dental/alveolar region and mandibular condyles. Mark unavailable landmarks as missing; do not fabricate them.
6. Verify occlusion/articulation between the mandibular condyles and temporal fossae only after both meshes are in a confirmed common coordinate frame.
7. Render front, left, right, top, bottom and oblique views from the imported reference collection and save a reproducible report.

## Independent public reference candidate

The official BodyParts3D LSDB Release 4.0 catalog is a separate possible source for skull verification:
- Skull / cranial and facial bones: FMA46565.
- Mandible: FMA52748.
- Official download: https://dbarchive.biosciencedbc.jp/en/bodyparts3d/download.html
- Current LSDB download license: CC BY 4.0, with required attribution to the Database Center for Life Science.

This license applies to the current LSDB distribution, **not automatically to the user-supplied STL pair**. The supplied pair's own provenance and license remain unknown until their originating source is identified. Do not redistribute those files in the repository or commercial build until rights are confirmed.

## Approved integration direction

Пользователь подтвердил, что череп и нижнюю челюсть будем переносить к скелету AutoMindAI. Целевой способ интеграции: отдельные reference-меши с калиброванным преобразованием в систему координат MHR; череп привязывается к `head` только после проверки landmarks и масштаба. Нижняя челюсть остаётся отдельным объектом; ось/центр вращения ВНЧС определяется по обоим мыщелкам и суставным поверхностям, а не задаётся приблизительно. На этом этапе не добавлять новые deform joints и не перепривязывать skin weights.

Порядок работ:
1. Импортировать исходные STL в отдельную Blender-сцену/коллекцию без изменения вершин исходников.
2. Установить единицы, оси, handedness и origin по достоверным метаданным; построить диагностические landmark-маркеры.
3. Проверить симметрию, срединную плоскость, орбиты, скуловые дуги, зубные/альвеолярные области, мыщелки и суставные поверхности.
4. Сопоставить череп с MHR head через временный calibration transform; проверить положение относительно шеи и лицевой области.
5. Проверить челюстную артикуляцию на отдельном preview-контроллере; только после проверки предложить runtime-схему.
6. Сохранить front/left/right/top/bottom/oblique renders и машинный отчёт; исходные STL и MHR остаются неизменными.

## Rig and deformation safeguards

- MHR-126, source FBX, bind pose, hierarchy, skin weights and facial animation remain unchanged.
- No new MHR joints are created by this reference import.
- No parenting, constraints, skinning, weight transfer or runtime deformation.
- Jaw articulation may be evaluated only on a disposable preview rig after the source meshes' frame and landmarks are verified. It must not replace the existing facial animation or jaw controls.

## Results of STL integrity and topology audit (2026-12-15)

### SKULL_CRANIAL_MAXILLA.stl
- Size: 41,478,484 bytes; binary STL; 829,568 triangles.
- SHA-256: `45062e731484a25ce2811dc0a9dd54a7daf15af2a78d2e0573516b8d71d3d647`.
- Bounds: X 166.479–307.374, Y 126.413–316.238, Z 1562.653–1723.709.
- One connected component; watertight; consistent winding.
- Zero-area facets: 0; repeated-vertex facets: 0; duplicate facets: 0; boundary edges: 0; non-manifold edges: 0.

### SKULL_MANDIBLE.stl
- Size: 3,785,484 bytes; binary STL; 75,708 triangles.
- SHA-256: `97288a0372c82f3d88e417a31dbdf998265ca838924d7b5683e19bd7858e3bc4`.
- Bounds: X 178.782–298.796, Y 134.145–224.063, Z 1515.400–1596.661.
- One connected component; watertight; consistent winding.
- Zero-area facets: 0; repeated-vertex facets: 0; duplicate facets: 0; boundary edges: 0; non-manifold edges: 0.

### Pair placement and unresolved data
- In the supplied numeric coordinate values, the mandible lies below the cranial mesh and their bounding regions overlap. This is only a preliminary geometric observation, not proof of correct occlusion, bite, or condylar articulation.
- STL does not encode linear units. The dimensions are plausible if interpreted as millimetres, but this is not evidence sufficient to declare mm.
- Axes, handedness, origin and transform are unknown.
- Пользователь идентифицировал источник как Visible Human. Точная коллекция/серия, донор и происхождение STL-производных не подтверждены. Лицензионные/условия использования именно этих STL требуют сверки с точным набором данных; распространение и коммерческое использование пока не разрешены.
- No mesh was transformed, repaired, merged, attached to MHR, or used for skinning/deformation.

Detailed machine-readable report: `assets/skull_reference_stl_audit.v1.json`.

## Provenance cross-check — Dropbox source folder

The connected Dropbox folder `/data skiliton` contains the two audited skull STL files and a separate archive named `Final 3D STL Models-stl (1).zip` with `MetaData (1).zip`. The latter archive's README identifies the University of Denver Center for Orthopaedic Biomechanics Visible Human lower-extremity geometry dataset and states CC BY 4.0. The official University of Denver dataset record confirms that this release contains pelvis-to-feet bones, lower-extremity muscles, cartilage and ligaments—not a skull/mandible model set:
- https://digitalcommons.du.edu/visiblehuman/2/
- Dataset DOI: https://doi.org/10.56902/COB.vh.2022.0
- Andreassen et al., Scientific Data (2023): https://doi.org/10.1038/s41597-022-01905-2

The archive was inspected: its final STL collection contains lower-extremity structures and no cranial or mandibular STL entries. Therefore its CC BY 4.0 license and metadata cannot be applied to `SKULL_CRANIAL_MAXILLA.stl` or `SKULL_MANDIBLE.stl`. The user's stated Visible Human origin remains recorded as user-provided provenance, but the exact skull dataset, subject, derivation and applicable license remain unverified. Keep repository redistribution and commercial use of the skull pair blocked until that exact source is matched.

### Separate whole-body BoneHub candidate

A separate public dataset was found: [BoneHub Visible Human Full-Skeleton](https://huggingface.co/datasets/BoneHub/visible-human-3d-models), DOI `10.57967/hf/10464`. Its dataset card declares CC BY 4.0 and explicitly lists the two exact mesh names `SKULL_CRANIAL_MAXILLA.stl` and `SKULL_MANDIBLE.stl`, under the female subject path `visible_human_3d_models/CT/Mesh/02_Female/SKULL/`. It also states that the cranium and maxilla are a combined label and the mandible is separate.

This is a much stronger provenance candidate than the unrelated Denver lower-extremity archive, but filenames and path alone are not byte-level proof. A new GitHub workflow downloads the pair from pinned dataset revision `9cdfccf` and compares size + SHA-256 against the Dropbox files. Until that check returns `SOURCE_MATCH_CONFIRMED`, keep the user files' source/license status pending. The BoneHub dataset is CT-derived, not cryosection-derived; do not describe the STL pair as a direct cryosection mesh.

## Blender staging tool

Добавлен `tools/stage_visible_human_skull.py`. Скрипт рассчитан на Blender 4.2 и принимает официальный MHR LOD0 FBX плюс два STL. Он создаёт отдельные коллекции `MHR_126_SOURCE_IMMUTABLE` и `REFERENCE_EXTERNAL_ANATOMY/USER_SKULL_VISIBLE_HUMAN_PENDING`, проверяет наличие 126 костей и `c_head`/`c_jaw`, сохраняет `.blend`, JSON-отчёт и шесть ортографических диагностических изображений исходной пары. Скрипт намеренно не совмещает меши и не меняет исходные вершины, bind pose, веса, иерархию или facial rig.

Скрипт добавлен в ветку, но ещё не исполнен: в текущей рабочей среде Blender runtime и исходный MHR FBX отсутствуют. Следующий шаг — запуск в Blender 4.2 с официальным `lod0.fbx` и двумя локальными STL; затем landmark-based alignment на disposable copy.

### Neutral STL import hardening

The staging importer now passes explicit neutral settings to both the current `bpy.ops.wm.stl_import` API and the legacy `bpy.ops.import_mesh.stl` API: scale 1.0, scene-unit conversion disabled, Y-forward/Z-up. This is an identity axis mapping in Blender's default coordinate convention and retains the STL numeric coordinates; it is **not** a claim that the source anatomy is Y-forward/Z-up, millimetres, or right-handed. The importer records these settings and the resulting object matrices/scales in the report.

Before import, the script verifies each input's exact byte size and SHA-256 against the existing audit manifest. A renamed, substituted, or modified STL fails closed rather than silently staging a different mesh. A CI contract test checks these constants against `assets/skull_reference_stl_audit.v1.json` and verifies that the importer keeps all anatomical-frame metadata unknown. This is a reproducibility safeguard, not a replacement for running Blender or visually reviewing the imported scene.

## Current status
- Binary file integrity and mesh topology: PASSED for both files.
- Coordinate frame and units: PENDING.
- Anatomical landmark and joint fit review: PENDING.
- Source family: USER-IDENTIFIED AS VISIBLE HUMAN; exact collection/series and STL derivation PENDING.
- License/terms for these STL derivatives: PENDING exact source match.
- Blender scene import and final multi-view render: NOT YET PERFORMED.
- MHR-126, source FBX, bind pose, hierarchy, skin weights and facial animation remain unchanged.

## Visible Human source note

The user identified the skull pair as originating from Visible Human. This is recorded as user-provided provenance, not as independently verified file lineage. The NLM Visible Human Project includes male/female whole-body image datasets and additional head images; the exact collection and donor behind these STL derivatives must still be identified. NLM states that access to its datasets has been governed by current Terms and Conditions since July 2019; these terms and source attribution must be checked against the exact derivative workflow before repository redistribution or commercial release. See https://www.nlm.nih.gov/research/visible/index.html and https://www.nlm.nih.gov/research/visible/getting_data.html.
