# MHR-126: аудит глаз, зубов и языка

Дата проверки: 2026-12-23  
База исходников: commit `6dbb43fdf3db9f6d1f7ed624e4314d05779e6186`  
Источник геометрии: официальный Meta MHR v1.0.1 LOD0 FBX, импорт Blender 5.3.0.  
Режим: только чтение; исходный FBX, armature, bind pose, mesh и Skin Weights не менялись.

## 1. Что подтверждено импортом

LOD0 импортируется как:
- одна armature `body_world`, 126 костей;
- один mesh `body_mesh`, 73 639 вершин;
- 100 vertex groups;
- 117 shape keys `shape_0` … `shape_116` (Basis отдельно).

В проверенном LOD0 нет отдельных Blender mesh-объектов с именами Eyes, Teeth или Tongue. Это означает, что данный импорт не подтверждает наличие отдельных глазных, зубных или язычных мешей. Это не доказывает, что такие объекты нельзя создать из других официальных ресурсов или отдельных экспортов.

## 2. Глаза

В MHR skeleton присутствуют:
- `l_eye` (bone index 123);
- `r_eye` (bone index 121);
- `l_eye_null` и `r_eye_null` — helper-кости.

В `body_mesh` кости глаз не имеют прямых Skin Weights. Отдельного eye mesh в проверенном LOD0 также не обнаружено.

В официальном каталоге выражений MHR есть отдельные направления взгляда:
- coefficients 14–15: `eyesLookDown_L/R`;
- 16–19: `eyesLookLeft/Right_L/R`;
- 20–21: `eyesLookUp_L/R`.
Они соответствуют shape keys `shape_59` … `shape_66` по правилу `shape_(45 + coefficient_index)`.

Код `src/avatar/mhr_expression_adapter.cpp` содержит два отдельных пути: `map()` выдаёт 14 семантических мимических каналов, а `map_gaze()` читает восемь коэффициентов взгляда 14–21; `map_eye_target()` переводит их в yaw/pitch и blink для обоих глаз. Это отдельный C++ результат `EyeTarget`, а не доказательство вращения костей в Unreal.

`MhrExpressionRuntimeComponent.cpp` содержит Audio2Face → MHR индексы 14–21. В режиме `MhrNativeShapeKeys` он передаёт все 72 подписанных коэффициента в существующий `AvatarFaceAnimationComponent`, поэтому официальные shape keys `shape_59`…`shape_66` доступны через этот путь. В режиме `AvatarMorphTargets`/`MetaHumanFaceCurves` таблица `MhrBindings` не содержит gaze coefficients: там передаются 14 мимических каналов и усреднённый `mouthPucker`. Следовательно, нельзя считать gaze одинаково подключённым во всех режимах.

После интеграции PR #467 и #468 MHR gaze подключён к существующим runtime-выходам без отдельного конкурирующего writer: в `AvatarMorphTargets` коэффициенты 14–21 маршрутизируются через `AvatarFaceAnimationComponent::SetGaze`; в `MetaHumanFaceCurves` используется отдельный внешний MHR gaze layer `FaceCurveDriverComponent`, аддитивно объединяемый с host gaze и передаваемый через сглаженный `FCompanionGazeParameters` в AnimBP-facing output. Режим `MhrNativeShapeKeys` сохраняет native shape keys единственным writer. Это подтверждает source-level маршрутизацию, но не прямое вращение `l_eye/r_eye` костей и не визуальную работу конкретного MetaHuman AnimBP/eye-control rig. `EyeOpticsMaterialComponent` по-прежнему ищет SkeletalMeshComponent с именем `Eyes`, но такой объект отсутствует в проверенном LOD0; отдельная глазная геометрия и материальная реакция зрачка остаются неподтверждёнными.

`EyeOpticsMaterialComponent` ищет отдельный компонент/меш с именем `Eyes`. Такой объект отсутствует в проверенном LOD0. Следовательно, автоматическое обнаружение EyeMesh на одном только этом импорте не подтверждено. Материальная реакция зрачка и физическое вращение глаз не считаются проверенными.

**Вывод по глазам:** кости и морф-каналы взгляда есть, но соответствие bone → eye geometry и автоматическая привязка EyeOptics к официальному LOD0 не доказаны. Не добавлять веса к `l_eye/r_eye` и не вращать кости вслепую. Сначала установить точную геометрию глаз, материалы и фактический runtime путь.

## 3. Зубы

Кость `c_teeth` присутствует в 126-bone skeleton, но не имеет положительных весов в `body_mesh`. Отдельного teeth mesh в проверенном LOD0 нет. В найденных runtime-компонентах нет подтверждённой привязки отдельной зубной геометрии к `c_teeth`.

**Вывод по зубам:** наличие кости не подтверждает наличие зубной геометрии или работающей анимации. Не создавать веса и не менять родительскую связь. Нужен отдельный проверенный зубной объект/ресурс и подтверждение его attachment/animation contract.

## 4. Язык

Присутствуют пять костей:
`c_tongue0` — основание, `c_tongue1` — задний сегмент, `c_tongue2` — средний, `c_tongue3` — передний, `c_tongue4` — кончик.

Ни одна из пяти костей не имеет прямого положительного влияния в `body_mesh`; отдельного tongue mesh в LOD0 нет. В MHR face-expression catalog нет четырёх семантических коэффициентов `tongueOut`, `tongueUp`, `tongueDown`, `tongueCurl`. Поэтому эти четыре канала правильно остаются неподключёнными к MHR expression coefficients до появления отдельной проверенной реализации.

При этом `AvatarFaceAnimationComponent` и `FaceCurveDriverComponent` уже формируют tongue intent curves для речи. Эти выходы сами по себе не доказывают, что выбранный MHR mesh/Animation Blueprint имеет геометрию и деформацию языка. Передача таких кривых в отсутствующие или неподтверждённые цели не должна считаться работающей анимацией.

**Вывод по языку:** сохранять все пять native MHR joints и текущие speech/tongue curves. Не синтезировать морфы, не назначать произвольные MHR shape_N и не создавать веса без валидированного tongue mesh и теста деформации.

## 5. Матрица статуса

| Подсистема | Статус аудита | Что подтверждено | Что не подтверждено |
|---|---|---|---|
| Глазные кости | PASS структурно | `l_eye/r_eye` и helper-кости присутствуют | skinning к отдельной eye geometry |
| Взгляд через MHR expressions | PASS source-level | коэффициенты 14–21 маршрутизируются в `MhrNativeShapeKeys`, `AvatarMorphTargets` и `MetaHumanFaceCurves` без конкурирующего writer | визуальная проверка конкретного MetaHuman AnimBP/eye-control в UE 5.6 |
| EyeOptics | REVIEW_REQUIRED | компонент ищет mesh `Eyes` | такой mesh не найден в LOD0; material slots не проверены |
| Зубы | REVIEW_REQUIRED | `c_teeth` присутствует | отдельная геометрия, веса, attachment и анимация |
| Язык | REVIEW_REQUIRED | пять native joints и speech intent curves присутствуют | tongue mesh, skin weights и рабочая деформация |
| UE 5.6 | NOT RUN | статический исходный код осмотрен | нативный импорт, Blueprint graph и runtime preview |

## 6. Следующие безопасные проверки

1. Получить/выделить официальные eye, teeth и tongue geometry resources (если они предусмотрены лицензированным MHR asset package) и зафиксировать точные object names, vertex counts, materials и skeleton bindings.
2. Для глаз проверить соответствие `l_eye/r_eye` фактическим глазным мешам, направление локальных осей, pivot, convergence и blink/eyelid graph.
3. Для зубов проверить attachment к `c_teeth` или иному официально заданному parent; не выбирать parent по имени без проверки исходной иерархии/документации.
4. Для языка проверить skinning на пяти native joints на отдельном tongue mesh. Только затем решать, как четыре speech intent channels управляют pose/Control Rig.
5. В UE 5.6 на временной копии выполнить импорт и runtime preview: neutral, blink, gaze up/down/left/right, jaw open, speech visemes и tongue poses. Сравнить кадры до/после и проверить отсутствие дрейфа.
6. До успешных проверок оставить production deformation для глаз/зубов/языка неподтверждённой.

## Ограничения

Этот аудит не заменяет просмотр лицензированных исходных asset packages, нативную сборку Unreal Engine 5.6, проверку Animation Blueprint/Control Rig или визуальный runtime-тест. Он не разрешает менять 126-bone skeleton, bind pose, Skin Weights или существующие компоненты лицевой анимации.


## 7. Проверка источника официальной геометрии

CI workflow загружает именно официальный архив Meta MHR v1.0.1:
`https://github.com/facebookresearch/MHR/releases/download/v1.0.1/assets.zip`

В архиве проверяются семь исходных FBX: `lod0.fbx`–`lod6.fbx`; лицензия из архива сохраняется как Apache-2.0. В текущем checkout семь исходных FBX присутствуют как обычные Git binary blobs, а не как Git LFS pointers. Они не заменены экспортами или сгенерированной геометрией.

Повторная проверка отчёта импорта LOD0 показывает:
- mesh objects: ровно один — `body_mesh`;
- 73 639 вершин, 100 vertex groups, 117 shape keys;
- из групп, содержащих eye/teeth/tongue/jaw в имени, присутствует только `c_jaw`;
- отдельных объектов `Eyes`, `Teeth`, `Tongue` в отчёте нет.

Следовательно, текущий официальный MHR v1.0.1 FBX-набор, используемый этим workflow, не предоставляет отдельные глазные, зубные и язычные меши как отдельные Blender objects в LOD0. Это не доказывает отсутствие таких ресурсов в других лицензированных MetaHuman/UE content packages; их нельзя подменять догадками. Следующая проверка должна искать их в отдельном MetaHuman Creator/Fab/UE content package, который пользователь имеет право использовать, и фиксировать исходный путь, лицензию, object names, mesh counts, материалы и skeleton/attachment bindings до импорта.

**Ограничение доступа:** в текущем GitHub workflow нет шага, который скачивает отдельный MetaHuman Creator/Fab character package или извлекает eye/teeth/tongue meshes из него. Поэтому такие дополнительные ресурсы пока не получены и не проверены.

## 8. Уточнение runtime-проверки на commit `761d0f012c64ce2583832aafcdf185d7c4c89fb6`

Повторная сверка исходников после интеграции обновила статус глазного runtime-маршрута:

- `MhrExpressionAdapter::map_gaze()` и `map_eye_target()` реализованы; C++ unit tests проверяют порядок коэффициентов 14–21, знаки yaw/pitch, ограничения углов и нейтрализацию NaN/Inf.
- `UMhrExpressionRuntimeComponent` содержит Audio2Face mappings для gaze coefficients 14–21. Полный native-shape-key режим передаёт все 72 signed coefficients; семантические AvatarMorphTargets/MetaHumanFaceCurves маршруты не включают gaze в `MhrBindings`.
- В Unreal-компоненте нет вызова `map_eye_target()` и применения `EyeTarget` к native eye bones или Control Rig. Наличие проверенного C++ mapper не равно завершённой интеграции в UE.
- MHR LOD0 morph audit подтвердил ненулевые vertex deltas у `shape_59`…`shape_66` (глазные направления взгляда), но этот статический аудит не подтверждает корректный runtime preview или отдельные глазные меши.
- В официальном LOD0 по-прежнему один `body_mesh` (73 639 source vertices), отдельные Eyes/Teeth/Tongue mesh objects не найдены. `c_teeth` и пять `c_tongue0`…`c_tongue4` присутствуют в скелете, но их прямые веса в `body_mesh` отсутствуют.

**Обновлённый статус после PR #467/#468:** MHR gaze mapper и source-level маршруты для `MhrNativeShapeKeys`, `AvatarMorphTargets` и `MetaHumanFaceCurves` подтверждены. Визуальная проверка конкретного MetaHuman AnimBP/eye-control wiring в UE 5.6 не выполнялась. Отдельная eye geometry, teeth/tongue geometry и их деформация остаются неподтверждёнными. Никакие кости, bind pose, меши или Skin Weights не изменялись.

## 9. Дополнительные количественные результаты артефакта Blender 5.3.0

- MHR LOD0: 126 костей, один `body_mesh`, 73 639 вершин, 100 vertex groups; импорт `PASS_IMPORT`.
- Экспортированный GLB: 126 joints, 75 666 вершин, 117 morph targets; соответствие source FBX → GLB: 0 unmatched vertices, 0 weight-mismatch vertices, maximum weight delta `1.1920928955078125e-07`.
- Skin Weights: 0 unweighted vertices, 0 non-normalized vertices, 0 out-of-range joint indices, максимум 7 влияний на вершину; bind-pose max vertex drift `2.77e-07`.
- 26 deform bones не имеют прямых весов: 11 имеют weighted descendants, 15 не имеют weighted descendants. Это требует review источника/назначения костей, а не автоматической генерации весов.
- Short-bone audit: `l_foot` и `r_foot` имеют длину около `0.0001` world units и не имеют vertex groups; обе стороны требуют проверки назначения в source rig. Wrist twist bones имеют по 2328 influenced vertices и проходят disposable-copy deformation probe. Весь аудит read-only, SHA-256 исходника до/после совпадает.
- Мышечная calibration workspace содержит 26 coarse bindings и 52 скрытых locator-а; размещённых и проверенных attachment points — 0. Production deformation выключена. Это шаблон для ручной анатомической калибровки, не готовая мышечная система.

Эти результаты не разрешают менять исходные веса, исправлять короткие кости автоматически или включать production deformation без ручной проверки анатомических landmark-ов и тестов на disposable copies.


## 10. Независимый import inventory в Blender 3.0.1 (2027-01-01)

Дополнительно выполнен read-only импорт того же `lod0.fbx` в Blender 3.0.1 через `tools/audit_mhr_fbx_visual_data.py`. Полный машинный результат сохранён в `docs/audits/MHR_LOD0_IMPORT_DATA_AUDIT_2027-01-01.json`; SHA-256 исходного файла в отчёте совпадает с `MHR_FBX_SHA256_MANIFEST.json`.

Результат именно этого импорта:
- одна armature `body_world`, 126 костей;
- один mesh `body_mesh`, 73 639 вершин и 147 274 polygons;
- один UV layer `UVMap`, ноль material slots и ноль внешних/packed image assets, обнаруженных импортёром;
- 235 shape-key blocks; найдены 117 пар имён `shape_0`…`shape_116` и `shape_0.001`…`shape_116.001`;
- во всех 117 парах координаты вершин совпадают: maximum position delta `0.0`, changed vertices `0`.

Это отличается от ранее сохранённого Blender 5.3.0 отчёта, в котором инвентаризировано 117 shape keys. Результат 3.0.1 фиксирует поведение конкретной версии FBX importer и не доказывает, что все исходные shape targets отсутствуют или что сам FBX повреждён. До выяснения причины не удалять `.001` блоки и не переименовывать morph targets автоматически. Нужна повторная проверка в Blender 5.3.0/поддерживаемой версии и в UE 5.6 с просмотром фактических shape-key curves и деформации нескольких контрольных коэффициентов.

Команда для воспроизведения из корня репозитория:

```bash
blender --background --factory-startup --python tools/audit_mhr_fbx_visual_data.py -- \
  --fbx Unreal/AutoMindAICompanion/Content/Characters/MHR/SourceFBX/lod0.fbx \
  --output docs/audits/MHR_LOD0_IMPORT_DATA_AUDIT_2027-01-01.json
```

Скрипт отказывается работать в интерактивной Blender-сессии, принимает явные пути FBX/output и не содержит абсолютных путей временной песочницы. Инвентаризация не доказывает внешний вид, корректность импорта в Unreal или качество facial deformation.

## 11. Проверка non-destructive GLB preview и сохранности skin weights

Для проверки Qt Quick 3D preview на disposable working scene собран `automindai_mhr126_lod0_preview.glb` из официального LOD0. Скрипт `tools/build_mhr_glb_preview.py` удаляет `.001` shape-key блок только после проверки полного совпадения всех координат вершин с базовым блоком. Исходный FBX не меняется. На export включён `export_all_influences=True`, чтобы не ограничивать skinning четырьмя влияниями.

Результат Blender 3.0.1:
- 1 body mesh, 73 639 исходных вершин, 147 274 polygons; 126 bones;
- 117 уникальных morph targets после удаления 117 подтверждённых дубликатов; все 117 имеют ненулевую деформацию относительно Basis, gaze targets `shape_59`…`shape_66` также ненулевые;
- GLB: 75 666 вершин, 126 костей, до 7 влияний на вершину; предупреждение об усечении до четырёх влияний отсутствует;
- независимый `tools/audit_mhr_fbx_glb_correspondence.py`: `PASS`; 75 666/75 666 exported vertices сопоставлены, 0 unmatched source vertices, 0 unmatched GLB vertices, 0 weight mismatch; max weight delta `0.0`; maximum position error `7.4267e-7`; исходный FBX и GLB не изменялись аудитом.

Машинный отчёт соответствия: `docs/audits/MHR_LOD0_GLB_CORRESPONDENCE_2027-01-01.json`. GLB preview размером 219 778 832 bytes оставлен в игнорируемом `build/mhr-preview/` и не включён в Git. Его SHA-256: `dbea2e3d71f5067716fe3153e73422d359cffd664c72d624568b7920d847828d`.

Preview остаётся техническим: нейтральный материал синтезирован локально, нет отдельных eye/teeth/tongue/hair meshes, нет экспортированных facial animation clips, а semantic mapping на Android/UE controls не выполнялся. Это подтверждает геометрию, skeleton и skin weights при экспорте FBX→GLB, но не заменяет открытие GLB в Qt Quick 3D/UE 5.6 и визуальную проверку на целевом устройстве.
