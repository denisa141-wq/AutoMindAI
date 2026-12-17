# Сверка анатомии AutoMindAI с Écorché, Z-Anatomy и Visible Human Female

Статус: сравнение имён и исходных каталогов выполнено; все 10 недостающих записей 206-костного инвентаря найдены в закреплённом Z-Anatomy skeletal GLB; автоматический экспорт отдельного reference-пакета добавлен в CI и ожидает выполнения.

## 1. Не смешивать риг и анатомические структуры

| Слой | Состав | Фактическое состояние |
|---|---:|---|
| Meta MHR | 126 joints/bones рига | Канонический риг; неизменяемый |
| Стандартный взрослый скелет | 206 костей | Отдельный анатомический инвентарь |
| Écorché | 198 bone mesh-объектов | 195 отдельных записей + 3 части грудины; грудина объединяется в одну анатомическую кость, итого 196 структур |
| Main AutoMindAI muscle registry | 21 группа мышц | Справочные описания |
| MHR muscle binding registry | 26 coarse bindings | 0 откалиброванных точек прикрепления |
| Main tendon registry | 0 отдельных записей | Сухожильная геометрия/крепления не закрыты |
\nВ существующем 21-групповом каталоге 10 групп не имеют отдельной coarse MHR binding-записи: supraspinatus, infraspinatus, teres minor, subscapularis, brachialis, brachioradialis, external oblique, gluteus medius, iliopsoas и soleus. В Z-Anatomy найдены отдельные meshes для первых девяти; iliopsoas представлен более детально отдельными iliacus и psoas major. Это покрытие геометрией, а не готовые точки origin/insertion или MHR attachment mapping.


MHR-126 не является списком 126 человеческих костей. Отсутствие отдельного joint не доказывает отсутствия костной поверхности внутри MHR SkeletalMesh. Дополнительные анатомические объекты должны оставаться отдельными Static Mesh references.

## 2. Десять костных структур, отсутствующих в Écorché

В assets/anatomical_skeleton_206_inventory_v1.json уже было 10 записей со статусом NOT_DOWNLOADED_REFERENCE_CANDIDATE. Все десять найдены по именам в pinned Z-Anatomy skeletal GLB:

| Структура | Сторона | FMA | Имя в Z-Anatomy |
|---|---|---|---|
| Triquetrum (трёхгранная кость запястья) | левая | FMA23715 | Triquetrum bone.l |
| Triquetrum | правая | FMA23715 | Triquetrum bone.r |
| Подъязычная кость | срединная | FMA52749 | Hyoid bone |
| Malleus (молоточек) | левый | FMA52753 | Malleus.l |
| Malleus | правый | FMA52753 | Malleus.r |
| Incus (наковальня) | левая | FMA52752 | Incus.l |
| Incus | правая | FMA52752 | Incus.r |
| Stapes (стремечко) | левое | FMA52751 | Stapes.l |
| Stapes | правое | FMA52751 | Stapes.r |
| Coccyx (копчик) | срединный | FMA20229 | Coccyx |

Это 10 анатомических костей/экземпляров, а не 10 новых MHR joints. Источник геометрии закреплён на commit 8ca3b7421bcfbe88b85859eb1983d5cf79f21749. Экспорт в OBJ/FBX выполняется отдельным workflow.

## 3. Что уже есть и не нужно дублировать

- Écorché содержит лопатки, лучевые, локтевые и малоберцовые кости как отдельную reference-геометрию.
- PR #298 описывает восемь вспомогательных анатомических костей: левые/правые scapula, radius, ulna и fibula. Их координаты и ориентации пока не откалиброваны. Это не новые кости внутри MHR-126.
- Z-Anatomy содержит эти же костные структуры, но в этой части геометрия дублирует уже найденные структуры Écorché. Не создавать второй экземпляр без отдельной причины.
- Элементы запястья/предплюсны, рёбра, позвонки и большинство костей черепа уже перечислены в 206-костном инвентаре и покрываются Écorché reference catalog. Три части грудины остаются отдельными mesh-компонентами одного взрослого sternum.

## 4. Что добавляет Z-Anatomy

Закреплённая сборка:
- Atlas builder: CognitionLabSNUC/open-anatomy-atlas, commit b2488616c5d7b8cb5b03bb9ee86eda911e3b6232.
- Z-Anatomy data: nqwrc/3d-anatomy, commit 8ca3b7421bcfbe88b85859eb1983d5cf79f21749.
- Режим: --commercial-safe --no-mirror.
- Лицензия итогового коммерчески допустимого набора: CC BY-SA 4.0. В сборку не входят некоммерческие модели inner ear и kidney.

В pinned GLB обнаружены:
- 277 именованных skeletal mesh nodes, включая все десять недостающих bone candidates;
- 349 nodes в joints GLB: по именам 234 ligament, 32 joint capsule, 12 meniscus, 4 labrum и 2 cartilage;
- 669 nodes в muscular GLB: по именам 339 muscle, 28 tendon, 6 aponeurosis, 40 fascia и 18 retinaculum.

Точный разбор по категориям mesh-объектов, точные дубликаты и число дополнительных структур фиксируются CI по построенному index.json, а не выводятся только из числа nodes.

Поскольку Écorché не содержит отдельного полного набора связок и фасций, эти структуры из Z-Anatomy добавляются в отдельный reference package. Уникальные мышечные и хрящевые mesh-объекты сравниваются с каталогом Écorché и существующими 21 группами; точные совпадения исключаются, отличающиеся имена сохраняются для последующей проверки.

## 5. Дополнение Visible Human Female

University of Denver Visible Human Female — отдельный женский источник нижних конечностей, от таза до голеностопа:
- 28 bone geometries;
- 76 muscle geometries;
- 16 cartilage geometries;
- 8 ligament geometries;
- 2 fat/fascia geometries;
- лицензия CC BY 4.0.

Это особенно полезный источник для женской анатомии ног и связок колена. Он не заменяет whole-body анатомию и не покрывает верхнюю часть тела. Пакет STL большой; его загрузка и координатная регистрация остаются отдельным этапом. Источник уже внесён в assets/anatomy_supplement_sources_v1.json, но пока не считается импортированным.

## 6. Что делает CI

Workflow: .github/workflows/anatomy-source-comparison.yml.

1. Загружает закреплённый Open Anatomy Atlas builder.
2. Строит Z-Anatomy в коммерчески допустимом режиме.
3. Сравнивает 206-костный inventory, 21 muscle group registry и 362 muscle meshes Écorché с Z-Anatomy.
4. Обязательно проверяет, что найдены все десять missing bone candidates.
5. Экспортирует недостающие кости, уникальные мышцы/хрящи и независимые ligaments/fasciae в OBJ.
6. Импортирует OBJ в Blender 4.2.23 и экспортирует FBX для Unreal.
7. Публикует артефакт automindai-anatomy-supplement-zanatomy с OBJ, FBX, metadata и сравнительным отчётом.

## 7. Защита основной модели

- MHR остаётся ровно 126 joints.
- Никакие дополнительные структуры не добавляются в канонический MHR armature.
- Не менять bind pose, bone hierarchy, transforms, facial curves, DNA/RigLogic и skin weights.
- Не переносить веса автоматически.
- Не выводить origin/insertion, суставные центры или deformation weights из совпадения названий.
- Все добавленные объекты — Static Mesh reference layer; runtime deformation выключена.
- Z-Anatomy derivative meshes распространяются по CC BY-SA 4.0 с обязательной атрибуцией.
- Visible Human Female meshes распространяются по CC BY 4.0 с атрибуцией Andreassen et al. и University of Denver.

## Источники

- Z-Anatomy: https://github.com/Z-Anatomy/Models-of-human-anatomy
- Z-Anatomy GLB export: https://github.com/nqwrc/3d-anatomy
- Open Anatomy Atlas builder: https://github.com/CognitionLabSNUC/open-anatomy-atlas
- BodyParts3D 4.0: https://dbarchive.biosciencedbc.jp/en/bodyparts3d/
- Visible Human Female: https://digitalcommons.du.edu/visiblehuman/
- Andreassen et al. (2023), DOI: https://doi.org/10.1038/s41597-022-01905-2
