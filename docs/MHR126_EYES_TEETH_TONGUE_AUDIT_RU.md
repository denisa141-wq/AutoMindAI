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

Код `AvatarFaceAnimationComponent` содержит ARKit-подобные `eyeLook*` выходы, а `MhrExpressionRuntimeComponent` содержит индексы MHR для направлений взгляда в таблице Audio2Face → MHR. Однако общий C++ адаптер `src/avatar/mhr_expression_adapter.cpp` возвращает только 14 каналов и не включает eye-look coefficients. Поэтому путь взгляда зависит от выбранного runtime provider/output mode; нельзя считать все пути эквивалентными.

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
| Взгляд через MHR expressions | PARTIAL | MHR coefficients 14–21 и shape_59–66 документированы | единый маршрут для всех runtime providers |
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

В архиве проверяются семь исходных FBX: `lod0.fbx`–`lod6.fbx`; лицензия из архива сохраняется как Apache-2.0. Текущий репозиторий хранит эти FBX через Git LFS, а не заменяет их экспортами или сгенерированной геометрией.

Повторная проверка отчёта импорта LOD0 показывает:
- mesh objects: ровно один — `body_mesh`;
- 73 639 вершин, 100 vertex groups, 117 shape keys;
- из групп, содержащих eye/teeth/tongue/jaw в имени, присутствует только `c_jaw`;
- отдельных объектов `Eyes`, `Teeth`, `Tongue` в отчёте нет.

Следовательно, текущий официальный MHR v1.0.1 FBX-набор, используемый этим workflow, не предоставляет отдельные глазные, зубные и язычные меши как отдельные Blender objects в LOD0. Это не доказывает отсутствие таких ресурсов в других лицензированных MetaHuman/UE content packages; их нельзя подменять догадками. Следующая проверка должна искать их в отдельном MetaHuman Creator/Fab/UE content package, который пользователь имеет право использовать, и фиксировать исходный путь, лицензию, object names, mesh counts, материалы и skeleton/attachment bindings до импорта.

**Ограничение доступа:** в текущем GitHub workflow нет шага, который скачивает отдельный MetaHuman Creator/Fab character package или извлекает eye/teeth/tongue meshes из него. Поэтому такие дополнительные ресурсы пока не получены и не проверены.