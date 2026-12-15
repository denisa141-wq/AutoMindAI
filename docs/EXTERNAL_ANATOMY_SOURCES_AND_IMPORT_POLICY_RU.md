# Внешние анатомические источники для AutoMindAI

Дата фиксации: 2026-12-15

## Цель

Собрать независимую reference-базу анатомических поверхностей и номенклатуры для отдельной Blender collection. Этот каталог не является заменой MetaHuman Rig (MHR-126), не содержит автоматических skin-weight transfer и не активирует runtime deformation.

## Выбранные источники и точная область использования

### 1. BodyParts3D — костные и общие анатомические поверхности

- Официальная страница загрузки: https://dbarchive.biosciencedbc.jp/en/bodyparts3d/download.html
- Официальная лицензия: https://dbarchive.biosciencedbc.jp/en/bodyparts3d/lic.html
- Доступный официальный архив геометрии: Release 4.0 OBJ (IS-A и PART-OF, polygon reduction 99%).
- Официальное уведомление от 2026-11-26 подтверждает, что текущая лицензия данных, выдаваемых LSDB, обновлена до CC BY 4.0, даже если некоторые старые OBJ headers ещё содержат CC BY-SA 2.1 Japan: https://dbarchive.biosciencedbc.jp/update_histories/180
- Обязательная атрибуция: "BodyParts3D, © The Database Center for Life Science licensed under CC Attribution 4.0 International".
- Использовать как отдельный reference source для анатомических объектов и FMA nomenclature. Не объявлять каждую модель медицински валидированной или подходящей для деформации без проверки конкретного объекта.

### 2. Z-Anatomy — детализированный атлас мышц, связок и фасций

- Официальная модельная база: https://github.com/Z-Anatomy/Models-of-human-anatomy
- Официальная лицензия и attribution: https://github.com/Z-Anatomy/Models-of-human-anatomy/blob/master/License.txt
- Модель Blender (.blend) опубликована в репозитории как Z-Anatomy.zip; Unity/FBX mirrors доступны в https://github.com/LluisV/Z-Anatomy/tree/PC-Version/Resources/Models/FBX
- Общая лицензия Z-Anatomy: CC BY-SA 4.0. Любые распространяемые производные модели, включающие Z-Anatomy, должны сохранять CC BY-SA 4.0 и attribution.
- Включённые сторонние материалы имеют отдельные условия. В частности, модели inner ear (CC BY-NC-SA 4.0) и kidney (CC BY-NC 4.0) нельзя автоматически переносить в коммерческую сборку. Их нужно исключить до отдельного подтверждения разрешения. Также учитывать Brainder/white matter и Cranial Nerves attribution.
- Использовать для названий, группировки, визуального обзора мышц/связок/фасций и отдельных mesh references после проверки объектной лицензии. Не переносить все объекты без инвентаризации.

### 3. Visible Human Female/Male — исследовательская геометрия нижних конечностей

- Официальная страница Университета Денвера: https://digitalcommons.du.edu/visiblehuman/
- Женский набор: https://digitalcommons.du.edu/visiblehuman/1/
- Публикация: Andreassen et al., Scientific Data 10, 34 (2023), DOI: 10.1038/s41597-022-01905-2.
- Данные включают оригинальные STL, final STL, metadata, aligned scans и segmentation masks в MHD/NRRD/3D Slicer.
- Raw STL заявлен источником как имеющий default edge length около 0.33 mm. Ранее по пользовательскому Final STL и volume metadata независимо подтверждён mm scale для этой конкретной копии.
- Dataset относится к нижним конечностям, а не к полному телу. Ручная сегментация могла включать субъективные решения; геометрии предоставляются as-is.
- CC BY 4.0, обязательная атрибуция и цитирование публикации/DOI.
- Использовать для исследования отдельных мышц, костей, хрящей и связок нижней конечности; не заявлять полного покрытия тела.

## Ограничения лицензирования

Не смешивать код и геометрию: лицензия C++/Python tools не изменяет лицензию mesh assets. Для каждого импортированного объекта сохранять source URL, source object name/ID, author/provider, license, attribution, retrieval date, source checksum, modifications и commercial-use status.

BodyParts3D current LSDB distribution и Z-Anatomy derivatives имеют разные условия. Не менять attribution на основе старых OBJ header без сохранения ссылки на официальное уведомление LSDB. Для Z-Anatomy не распространять NC third-party meshes в коммерческой сборке.

## Требуемая структура данных AutoMindAI

Каждый внешний объект должен иметь provenance record:
- `source_id`
- `source_url`
- `source_object_id`
- `source_name`
- `side` (left/right/midline/unspecified)
- `anatomical_region`
- `asset_type` (bone/muscle/tendon/ligament/cartilage/fascia/other)
- `license`
- `attribution`
- `retrieved_at`
- `source_sha256`
- `units`
- `coordinate_frame_status`
- `validation_status`
- `commercial_use_status`

Unknown values must remain explicitly unknown; never infer coordinate axes, origin, handedness, or attachment landmarks from a filename or visual appearance alone.

## Blender import policy

- Import source assets into a new collection named `REFERENCE_EXTERNAL_ANATOMY`.
- Preserve source meshes; do not remesh, decimate, smooth, mirror, rotate, scale or rename the originals in place.
- If a display transform is needed, apply it only to a duplicate and record the transform.
- Keep source-specific collections separate (BodyParts3D, Z-Anatomy, Visible Human).
- No parenting to MHR, no weights, no constraints and no runtime binding at this stage.
- Record unit/frame metadata per source. Visible Human STL mm scale does not establish Z-Anatomy or BodyParts3D coordinate frames.

## Validation gates

1. Download exact source archives and record size + SHA-256.
2. Extract into a staging directory; never overwrite source archives.
3. Inventory object names, counts, sides, mesh vertex/face counts and empty/invalid geometry.
4. Verify each object against its source license and attribution.
5. Inspect coordinate units, axis orientation, handedness, origin and transforms from source documentation/headers.
6. Import duplicates into Blender reference collections and inspect front/back/left/right/top/bottom.
7. Only after independent review, create a separate candidate mapping report to MHR-126. This does not authorize rig changes or weight transfer.

## Current execution status (2026-12-15)

- Official source pages and license terms inspected.
- Exact download endpoints and asset scopes identified.
- No new third-party mesh archive has yet been downloaded into this execution environment; no external source mesh is claimed as integrated.
- User-provided Visible Human Final STL and metadata were previously inspected; this document does not compare Original and Final archives.
- MHR-126, source FBX, bind pose, skin weights and facial animation system remain untouched.
- PR #232 remains a draft and is not merged.


## Дополнительная проверка лицензий и состава источников (2026-12-15)

### BodyParts3D LSDB Release 4.0 — отдельная поставка

Официальная страница LSDB указывает CC BY 4.0 (обновление лицензии от 2025-02-27) и обязательную атрибуцию:
"BodyParts3D, © The Database Center for Life Science licensed under CC Attribution 4.0 International".

Отдельное уведомление LSDB от 2026-11-26 поясняет, что некоторые OBJ могут сохранять устаревшие комментарии CC BY-SA 2.1 Japan, но действующая лицензия данных, скачиваемых непосредственно из LSDB, — CC BY 4.0. При получении конкретного архива необходимо сохранить это уведомление вместе с исходными OBJ headers и SHA-256 архива.

### Z-Anatomy — самостоятельный производный набор

Официальный License.txt Z-Anatomy распространяет содержимое атласа под CC BY-SA 4.0 и требует ту же лицензию для распространяемых производных работ. В том же License.txt отдельно перечислены исходные материалы:
- BodyParts3D — в атрибуции Z-Anatomy указана CC BY-SA 2.1 Japan;
- Z-Anatomy — CC BY-SA 4.0;
- Cranial Nerves and Foramina — CC BY 4.0;
- Anatomy of the Inner Ear — CC BY-NC-SA 4.0;
- Kidney — CC BY-NC 4.0;
- Brainder / White matter — отдельное происхождение, требующее сохранения соответствующей атрибуции.

**Важное разграничение:** новая лицензия CC BY 4.0 относится к отдельной текущей выдаче BodyParts3D с сервера LSDB. Она не должна автоматически переопределять лицензионные условия уже созданной производной модели Z-Anatomy. Для Z-Anatomy сохраняются CC BY-SA 4.0 и все перечисленные сторонние ограничения. Для коммерческой сборки NC-компоненты исключаются, пока не получено отдельное разрешение.

### Visible Human Female — пределы применимости

Страница University of Denver подтверждает CC BY 4.0, DOI 10.56902/COB.vh.2022.1 и публикацию Andreassen et al. (Scientific Data, 2023; DOI 10.1038/s41597-022-01905-2). Данные содержат нижние конечности: 28 уникальных костных объектов, 76 отдельных мышечных геометрий (38 на сторону), коленные связки и суставные хрящи. Это не полный скелет и не полная мышечная система тела.

Авторы указывают, что исходные сегментации создавались вручную и могли требовать субъективного определения границ. Поэтому геометрическая целостность STL сама по себе не подтверждает медицинскую точность. Для восстановления положения в пространстве необходимо исследовать соответствующие aligned scans и MHD/NRRD headers; опубликованная страница не задаёт готовую матрицу STL-to-MHR.

### Решение аудита

1. BodyParts3D LSDB Release 4.0 — допустимый кандидат для отдельной reference-коллекции после получения точного архива, фиксации SHA-256, инвентаризации и проверки OBJ headers.
2. Z-Anatomy — допустимый кандидат для отдельной reference-коллекции только при сохранении CC BY-SA 4.0, provenance и объектных исключений; NC-объекты не включать в коммерческую поставку.
3. Visible Human Female — использовать как нижнеконечностный исследовательский источник; не выдавать его за полнотелую анатомию и не совмещать с MHR до установления координатного преобразования.
4. Ни один из этих источников пока не объявляется импортированным в Blender или production-ready. Никакие source meshes, MHR bones, bind pose, skin weights или facial systems этим аудитом не изменялись.
