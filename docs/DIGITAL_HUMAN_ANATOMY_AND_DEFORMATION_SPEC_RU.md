# Цифровой человек AutoMindAI: анатомическая и деформационная спецификация

Статус: исследовательская спецификация для подготовки следующих этапов. Это не готовая карта прикреплений и не разрешение включать деформацию.

## 1. Архитектурный принцип

Сохранить текущий Meta MHR v1.0.1 rig (126 joints) как исходный animation rig. Не считать 126 joints полной анатомической моделью человека: это структура деформации и управления, а не полный набор отдельных анатомических костей, суставных поверхностей, связок, мышц и сухожилий.

Разделить данные на пять связанных, независимо версионируемых анатомических уровней:

1. **Скелет и суставы** — неизменяемый исходный Meta MHR v1.0.1 rig из 126 joints: канонические имена, parent hierarchy, bind transforms, суставные центры, оси, степени свободы и per-LOD joint subsets.
2. **Мышцы и сухожилия** — отдельные анатомические структуры и головки, начало/прикрепление, tendon/aponeurosis/ligament records, мышечные пути, via points, wrapping surfaces и функциональные связи с суставами.
3. **Поверхность тела и пропорции** — исходная геометрия MHR LOD0, анатомические ориентиры, измеряемые пропорции сегментов и проверенные соответствия attachment sites поверхности.
4. **Кожа и мягкие ткани** — подкожная жировая ткань, слои кожи, скольжение, складки, объёмные корректives и локальная симуляция мягких тканей.
5. **Лицо и мимика** — лицевая анатомия, FACS/AU, blendshapes, joint animation, gaze, eyelids, jaw, tongue и синхронизация речи.

Происхождение данных (source/provenance), лицензии, единицы измерения и confidence хранятся вместе с соответствующими структурами и не образуют отдельный анатомический уровень. Валидация является сквозным механизмом для всех пяти уровней: rig integrity, anatomy coverage, surface attachment, path/joint motion, deformation, face, LOD/runtime и Unreal Engine 5.6 gates.

Любая связь между анатомической структурой и MHR joint должна быть явной и иметь источник, систему координат, confidence и статус независимой проверки. Запрещены fuzzy-name matching и автоматическая подмена отсутствующей кости ближайшим joint.

## 2. Скелет, суставы и кинематика

Для каждого анатомического сегмента хранить:
- стабильный anatomical ID и отдельный MHR joint mapping;
- родительскую структуру и сторону;
- joint center, локальные оси и neutral pose;
- степени свободы (DOF), ограничения и допустимые диапазоны;
- reference frame, единицы измерения и источник;
- отличие anatomical joint от animation pivot, если они не совпадают.

Проверять не только совпадение имён и числа костей, но и ориентацию осей, длины сегментов, joint centers, parent chain, bind transforms и движение соседних сегментов. OpenSim рекомендует оценивать модель с учётом цели применения, экспериментальной базы, суставной геометрии, muscle geometry и диапазонов, в которых модель была валидирована.

**Важно:** MHR joints без отдельной лопатки, лучевой/локтевой или малоберцовой кости нельзя объявлять анатомическими эквивалентами этих костей. Такие связи должны иметь статус `no_direct_rig_bone` либо отдельный подтверждённый proxy mapping с описанием ограничений.

## 3. Мышцы и сухожилия: структура данных

Не использовать агрегатные записи вроде «сгибатели предплечья» или «квадрицепс» как окончательную анатомическую геометрию. Сохранять каждую исходную мышцу, головку и сухожилие отдельной записью, не теряя исходные ID, названия, стороны и отношения.

Минимальные поля мышечной записи:
- `id`, `canonical_name`, `source_name`, `side`, `muscle_group`, `head`;
- `origin_sites[]`, `insertion_sites[]` с типом attachment и ссылкой на анатомическую структуру;
- `fiber_direction`, `fiber_length`, `optimal_fiber_length`, `pennation_angle`, если источник действительно предоставляет эти данные;
- `physiological_cross_sectional_area` и `max_isometric_force` только при наличии валидного источника;
- `tendon_ids[]`, `innervation` и `function_actions[]`, если подтверждены источником;
- версия источника, лицензия, единицы и provenance.

Минимальные поля сухожилия:
- отдельный ID и тип (tendon, aponeurosis, ligament — не смешивать);
- proximal/distal attachment, переход мышца-сухожилие;
- slack length / stiffness только при наличии источника;
- path points, wrapping surfaces и диапазон поз, в которых они активны.

### Траектории

Прямая линия origin-to-insertion годится только для простых путей. Для мышц, огибающих кости, суставы или удерживателей, использовать промежуточные via points и wrapping surfaces. Некоторые точки пути должны активироваться в зависимости от позы/угла сустава. Проверять, что путь не проходит сквозь кость, соседнюю мышцу или поверхность тела при полном рабочем диапазоне движения.

OpenSim Gait2392 полезен как методический и сравнительный источник для нижней части тела и туловища: 23 DOF и 92 musculotendon actuators, представляющих 76 мышц. Это не готовая полная модель AutoMindAI: в ней ограниченное покрытие тела и известны ограничения в крайних позах. Переносить нужно определения и метод проверки, а не слепо копировать координаты.

## 4. Поверхностные ориентиры и калибровка на MHR

Координаты origin/insertion нельзя получать из имени кости или грубой пары segment_bones. Для каждой attachment site вести:
- анатомическое описание и источник;
- исходную точку в системе координат источника;
- соответствующий ориентир на MHR LOD0;
- mesh-local координату и, при необходимости, world coordinate;
- triangle/vertex reference, нормаль поверхности и способ проекции;
- расстояние проекции, confidence, reviewer и статус;
- известные расхождения анатомии и доступной геометрии MHR.

Bone-local координаты разрешать только через проверенную полную матрицу bind pose (translation, rotation, scale), а не как простое сложение с bone head. Проверять mirror symmetry, но не считать автоматическое зеркалирование доказательством правильности прикрепления.

Если структура отсутствует в риге или mesh, фиксировать gap, а не придумывать точку. Исходные FBX, bind pose, hierarchy и skin weights остаются read-only. Любые эксперименты — только на disposable duplicate.

## 5. Пропорции, поверхность тела и мягкие ткани

Масштабировать модель не одним глобальным коэффициентом. Использовать измеряемые сегментные пропорции и наборы анатомических маркеров: таз, плечевой пояс, локоть, запястье, колено, лодыжка и другие доступные ориентиры. Масштабирование должно согласованно обновлять joint frames, центры масс, attachment points, wrapping objects и длины зависимых элементов.

Разделять:
- геометрию костей и суставов;
- объём мышечных групп;
- подкожную жировую ткань;
- кожу и поверхностные складки;
- локальные зоны скольжения и контакта.

Для реалистичной деформации использовать уровни по стоимости: базовый skinning; pose-space/body correctives; helper joints/RBF; локальная симуляция мягких тканей там, где она оправдана. Не пытаться имитировать крупные объёмы только линейными morph targets. Epic описывает сочетание skinning, RigLogic, joint animation и vertex displacement; body correctives сохраняют объём, но требуют дополнительных вычислений.

## 6. Лицо, речь и мимика

Существующую систему `AvatarFaceAnimationComponent` и `FaceCurveDriverComponent` сохранять. Новый слой должен быть адаптером, а не заменой.

Использовать FACS как анатомически ориентированную схему описания действий лица:
- хранить AU отдельно от названий эмоций;
- связывать AU с конкретными мышечными действиями и наблюдаемыми деформациями;
- учитывать интенсивность, onset, apex, offset и асимметрию;
- комбинировать AU, не сводя каждую эмоцию к одному morph target;
- отдельно проверять глаза, веки, направление взгляда, челюсть, губы, щёки, нос и язык.

Проверить все каналы текущего MetaHuman Rig Definition. Для AutoMindAI ранее выявлено, что 14 из 18 семантических выражений сопоставлены, а 4 движения языка остаются без mapping. Не объявлять лицевой риг полностью готовым, пока язык, контакт губ/зубов, артикуляция фонем и синхронизация речи не пройдут отдельные тесты.

## 7. Валидация

Вводить отдельные gates, не объединять их в один зелёный статус:

1. **Rig integrity:** 126 joint IDs, hierarchy, bind transforms, per-LOD consistency.
2. **Anatomy coverage:** исходный перечень структур без потери IDs и сторон; отдельно считать muscles, heads, tendons, ligaments.
3. **Attachment validation:** source-backed origin/insertion, surface projection distance, independent review.
4. **Path validation:** отсутствие пересечений с костями/неверных прохождений в контрольных позах.
5. **Joint motion:** neutral pose, крайние и промежуточные диапазоны, отсутствие dislocation и чрезмерного растяжения.
6. **Deformation:** объём мышц и мягких тканей, складки, суставные корректives, self-intersection.
7. **Face:** FACS/AU, асимметрия, speech visemes, tongue/jaw/eye tests.
8. **LOD/runtime:** соответствие face DNA LOD и face SkeletalMesh LOD, качество и производительность на целевых устройствах.
9. **Engine gate:** отдельная проверка в установленном Unreal Engine 5.6 Editor; Blender/CI аудит не заменяет её.

Каждый gate должен сохранять артефакты проверки, версию данных, commit SHA, программную версию, параметры и итоговый статус. `deformation_ready` разрешать только после прохождения всех относящихся к структуре проверок.

## 8. Ресурсы и лицензии

| Источник | Применение | Лицензия / ограничение |
|---|---|---|
| Epic MetaHuman DNA / RigLogic documentation | Структура DNA, LOD, skin weights, joint animation, correctives, face rig | DNA — proprietary format; использовать только в рамках применимых Epic terms/EULA. Не считать открытой анатомической базой. |
| OpenSim Gait2392 | Суставная кинематика, мышечно-сухожильные пути и методика проверки нижней части тела/туловища | CC BY 3.0 для модели; сохранить авторство и публикации. Ограничения модели обязательны к учёту. |
| BodyParts3D | Отдельные анатомические 3D структуры и справочные mesh | CC BY 4.0; обязательная атрибуция: “BodyParts3D, © The Database Center for Life Science licensed under CC Attribution 4.0 International”. |
| FACS | Система анатомически описываемых лицевых действий | FACS manual защищён авторским правом и коммерчески распространяется; использовать опубликованные научные описания и собственные mapping-данные, не копировать защищённый manual. |

Перед импортом любого mesh или набора данных фиксировать точную версию, исходный URL, авторство, лицензию, разрешённые способы использования, преобразования и обязательную атрибуцию. Совместимость лицензий проверять отдельно для каждого файла и производного набора.

## 9. Источники

- Epic Games — MetaHuman DNA, Rig Definition and Rig Operation: https://dev.epicgames.com/documentation/metahuman/metahuman-dna-rig-definition-and-rig-operation
- Epic Games — MetaHuman Component / body correctives and LOD: https://dev.epicgames.com/documentation/metahuman/the-metahuman-component-for-unreal-engine
- Epic Games — DNA Asset Reference and LOD consistency: https://dev.epicgames.com/documentation/metahuman/metahuman-creator-dna-asset-reference-in-unreal-engine
- Epic Games — MetaHuman real-time animation (UE 5.6+): https://dev.epicgames.com/documentation/metahuman/realtime-animation
- OpenSim — Evaluating a Musculoskeletal Model: https://opensimconfluence.atlassian.net/wiki/spaces/OpenSim/pages/53084473
- OpenSim — Scaling model geometry and muscle attachments: https://opensimconfluence.atlassian.net/wiki/spaces/OpenSim/pages/53089158
- OpenSim — Gait2392/2354 model description: https://opensimconfluence.atlassian.net/wiki/spaces/OpenSim/pages/53086215
- OpenSim — Muscle paths, via points and wrapping: https://opensimconfluence.atlassian.net/wiki/spaces/OpenSim/pages/53088700
- BodyParts3D — official license: https://dbarchive.biosciencedbc.jp/en/bodyparts3d/lic.html
- FACS — anatomical action coding research overview: https://pmc.ncbi.nlm.nih.gov/articles/PMC3008166/
- FACS — official overview and manual licensing: https://www.paulekman.com/facial-action-coding-system/
- Soft tissue model characterization review (2023): https://www.sciencedirect.com/science/article/pii/S0965206X23000141

## 10. Порядок работ для AutoMindAI

1. Сверить полный архивный каталог 134 muscle definitions / 126 tendon definitions с main, сохранив все исходные ID, названия и связи.
2. Добавить provenance/license manifest для каждого внешнего анатомического источника.
3. Развернуть coarse groups в отдельные muscle heads и tendon records; отсутствующие данные оставить явно unresolved.
4. Сопоставить анатомические ориентиры с MHR LOD0 без изменения исходного рига.
5. Проверить paths, wrapping и диапазоны суставов на disposable duplicate.
6. Закрыть 4 недостающих tongue mappings и проверить речь/мимику.
7. Выполнить native Unreal Engine 5.6 validation.
8. Только после независимого review рассматривать включение деформации.

До выполнения этих пунктов текущие 26 coarse registry entries остаются очередью подготовки, а runtime muscle deformation и skin-weight transfer остаются выключенными.
