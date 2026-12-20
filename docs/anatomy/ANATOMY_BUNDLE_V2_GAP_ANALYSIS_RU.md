# Сверка новых анатомических архивов с AutoMindAI main

Дата проверки: 2026-12-20. Сравнение выполнено с актуальным main на базе `3aa658857aea6238a9d8a9a737ffb17308f333d3`. Это аудит и план безопасного импорта, а не утверждение, что геометрия уже перенесена в production.

## Решение

MHR-126 остаётся единственным runtime-ригом. Нельзя заменять skull/mandible, переносить веса или объединять донорскую геометрию с телом до прохождения проверок.

## Что уже есть в main

- Канонический MHR-126 и существующее присоединение черепа/челюсти к `c_head`/`c_jaw`: `assets/head_neck_anatomy_assembly.v1.json`.
- Реестр анатомии головы/шеи включает язык, внутренние мышцы языка, зубочелюстную область и гортань. Реестр не доказывает наличие production-геометрии.
- Контракт ротовой геометрии: `AM_Teeth_Upper`, `AM_Teeth_Lower`, `AM_Gums_Upper`, `AM_Gums_Lower`, `AM_Tongue`, `AM_Mouth_Cavity`. `docs/ORAL_GEOMETRY_EXPORT_AUDIT_RU.md` прямо фиксирует отсутствие GLB/GLTF/FBX/Blend production asset в текущем дереве.
- Диагностика MHR skull/TMJ: `docs/anatomy/MHR_SKULL_MEASUREMENT_FINDINGS.md`; положение `c_jaw` и артикуляция не утверждены.
- Écorché, Open Anatomy и ExternalGaps хранятся как отдельные reference layers; MHR rig/weights не заменяются.

## Что найдено в архивах

### bundle v2
- Таблица 126 костей MHR и отдельный bind-input CSV.
- Экспорт весов тела: 73 639 вершин, 218 422 влияния; таблица групп.
- Геометрия черепа, верхних/нижних зубов и языка.
- Экспортированные веса черепа и зубов/языка.
- Анализ выравнивания, компонентов черепа, контакта мышц с черепом, отчёты и Blender apply scripts.
- 32 процедурных зуба; зубы и язык смоделированы, не отсканированы.

### aligned Blend
- Отдельная копия сцены; согласно отчёту изменён только transform объекта skull.
- Не является доказательством валидной TMJ-артикуляции или готовой production-сцены.

### anatomy-v3 source snapshot
- Снимок исходников AutoMindAI, но не текущий main. Его нельзя переносить поверх main как полную замену.

## Сверка и пробелы

| Компонент | Состояние в main | Результат bundle v2 | Решение |
|---|---|---|---|
| MHR skeleton | 126 joints, canonical | 126-bone table | Сверить точную сигнатуру; не заменять |
| Body skin weights | Защищены в canonical MHR source | 73 639 weighted vertices | НЕ импортировать: число не совпадает с известными 75 666 вершинами MHR LOD0 |
| Cranium | Существующая skull/reference интеграция и отдельный user STL workflow | Open Anatomy skull mesh aligned | Не заменять выбранный user STL; отдельная reference-кандидатура после лицензии/landmark review |
| Mandible | Геометрия/attachment под TMJ review | Исходная сетка крайне грубая; в группе `c_jaw` 687/750 вершин — hyoid, только 63 — mandible | НЕ использовать как production mandible и не переносить веса |
| Teeth | Oral geometry contract есть; production geometry в main отсутствует по audit doc | 32 процедурных зуба + weights | Кандидат для отдельного unbound reference; сначала лицензия, mesh QA и pose validation |
| Tongue | Registry и runtime joint names существуют; production geometry требует проверки | Tongue OBJ + `c_tongue0..4` weights | Кандидат для отдельного unbound reference; не считать веса проверенными |
| Muscle skull contacts | Anatomy registry/reference layers | Contact report / attachment candidates | Только исследовательские данные; origins/insertions не утверждены |
| Blender apply scripts | В main уже есть import/validation workflows | Дополнительные scripts | Сначала diff/duplicate audit и тесты; не копировать дублирующие инструменты |
| Full aligned scene | No production geometry promoted | Separate aligned .blend | Сохранить как отдельный calibration artifact, не production asset |

## Блокирующие несоответствия

1. **Весовая топология:** 73 639 вершин в CSV против 75 666 вершин canonical MHR LOD0. Индексы нельзя переносить без точного vertex/topology identity map.
2. **Челюсть:** README bundle сообщает, что исходная группа `c_jaw` смешивает подъязычную кость и нижнюю челюсть: 687 вершин — hyoid, 63 — mandible. Это непригодно для jaw skinning.
3. **TMJ:** в bundle указан уход мыщелка примерно на 18 мм при открытии 24 мм; pivot validation остаётся незакрытой.
4. **Лицензия:** официальное уведомление DBCLS от 2026-11-26 подтверждает, что текущие данные BodyParts3D из официального архива распространяются по CC BY 4.0, а старые OBJ header-комментарии CC BY-SA 2.1 Japan устарели. Для конкретного skull mesh всё равно нужно закрепить точный исходный архив/версию и обязательную атрибуцию. Права на экспортированные MHR weights и procedural teeth/tongue требуют отдельной записи; общая лицензия BodyParts3D на них автоматически не распространяется.
5. **Blender:** apply script не был проверен запуском в Blender. Статические тесты без bpy не подтверждают успешную обработку сцены.

## Безопасный порядок дальнейшей интеграции

1. Получить авторитетную лицензию/provenance для каждого mesh и weight-файла.
2. Сравнить 126 bone names, parent chain и bind matrices с canonical MHR-126.
3. Получить точный vertex correspondence для body weights; без него оставить CSV как audit-only.
4. Отделить hyoid от mandible по подтверждённой геометрии; не делать это только по группам/именам.
5. Импортировать teeth/tongue в disposable scene как отдельные unbound static reference objects; проверить topology, normals, watertightness, occlusion и pose renders.
6. Проверить зубы/язык на канонических MHR nodes и существующем oral geometry contract, не меняя facial runtime.
7. Выполнить Blender runtime и UE проверки на отдельной копии. UE5.6 Editor/runtime по указанию пользователя помечать SKIPPED, не PASS.

## Проверки архива в текущей рабочей среде

- Все три ZIP прошли CRC test; traversal/absolute paths, symlink и duplicate-entry checks не выявили проблем.
- MHR-126 audit из Blend: 126 костей, 73 639 weighted vertices, 218 422 influences. Это подтверждает внутреннюю согласованность конкретного архива, но не совместимость с canonical MHR LOD0.
- Предыдущий снимок anatomy-v3 не использовать как замену текущему main.
- Blender runtime и UE5.6 runtime в этой среде не запускались.

## Итог

Сейчас можно принять в AutoMindAI результаты аудита и provenance metadata. Skull reference можно рассматривать под CC BY 4.0 после подтверждения точной версии исходного BodyParts3D архива и атрибуции; teeth/tongue и MHR weight exports требуют отдельного provenance/license record. Автоматический перенос body weights, mandible, skull attachment или jaw motion запрещён до устранения перечисленных блокеров.
