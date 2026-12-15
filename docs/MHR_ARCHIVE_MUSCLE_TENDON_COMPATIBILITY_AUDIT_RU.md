# Аудит анатомического архива: мышцы и сухожилия против Meta MHR-126

Дата аудита: 2026-12-14

## Источники и проверяемые факты

Проверен архив `AutoMindAI-мышцы но не все-final.zip`, исходники:

- `src/anatomy/reference_human.cpp`
- `src/anatomy/reference_human.hpp`
- `src/anatomy/muscle_system.cpp`
- `src/anatomy/muscle_system.hpp`
- `src/anatomy/mhr_binding.cpp`
- `src/anatomy/mhr_binding.hpp`

Архив содержит 67 исходных строк мышечных групп/голов. Функция `build_reference_muscles` создаёт левую и правую запись для каждой строки: **134 определения мышц**. Для этих определений создаются **126 определений сухожилий** (только для концов, у которых задана ненулевая длина). Это определения и параметры, а не готовая 3D-геометрия.

В архиве отсутствуют готовые mesh-файлы мышц и сухожилий. Поле `mesh_uri` формирует ожидаемый путь, но само по себе не создаёт asset. Следовательно, 134 мышечных и 126 сухожильных записей нельзя считать готовыми моделями.

## Несовпадение анатомических сегментов

Reference skeleton архива использует 15 категорий костей: pelvis, lumbar, thorax, neck, head, clavicle, scapula, humerus, ulna, radius, hand, femur, tibia, fibula, foot.

Канонический Meta MHR v1.0.1 LOD0 содержит 126 костей, но не имеет отдельных костей:

- scapula;
- radius;
- ulna;
- fibula;
- patella (при этом patella не входит и в 15 категорий костей reference skeleton архива; старый адаптер отдельно оговаривает, что квадрицепсовое сухожилие включает patellar ligament).

Это не просто различие названий. У MHR есть объединённые сегменты предплечья и голени, а также вспомогательные twist/control-кости. Нельзя объявлять их полными анатомическими эквивалентами отсутствующих костей.

## Риски старого адаптера из архива

В `src/anatomy/mhr_binding.cpp` обнаружены упрощённые правила:

- точки мышц, относящиеся к scapula, переносятся на clavicle с вычисляемым смещением;
- точки radius/ulna сводятся к lowarm/wrist;
- точки tibia/fibula сводятся к lowleg/ankle;
- движение плечевого пояса и предплечья моделируется через объединённые MHR-сегменты и суставы.

Эти правила могут быть полезны как исследовательская аппроксимация, но не являются доказанным анатомическим переносом энтезисов. В частности, преобразование reference-local координат нельзя автоматически считать корректной MHR bone-local трансформацией: для неё необходимы реальные матрицы bind pose и rotation-aware преобразование.

**Решение:** старый `mhr_binding.*` не переносить в production и не включать в runtime-деформацию без отдельной проверки. Его результаты не должны заменять исходную анатомию MHR или skin weights.

## Сопоставление с текущим main

Текущий `assets/mhr_126_muscle_bindings.json` содержит 26 записей coarse segment coverage. Это метаданные приблизительного охвата сегментов, а не 134 полноценных мышечных определения и не 126 сухожильных креплений.

Все имена в `segment_bones` должны разрешаться только по каноническому `assets/mhr_126_bone_catalog_ru.json`. Сопоставление по сходству строк, автоматическая смена стороны и fuzzy matching запрещены.

Новый `BoneNameResolver` решает только задачу точного разрешения имени кости. Успешное разрешение имени не подтверждает анатомическое место прикрепления и не включает деформацию.

## Что требуется для безопасного продолжения

1. Сохранить исходные 67 строк, 134 двусторонних определения и 126 сухожильных определений как reference dataset, не подменяя ими MHR runtime.
2. Построить отдельный отчёт по каждой мышце и сухожилию: исходные кости, сторона, тип прикрепления, наличие прямого MHR-сегмента и причина любого отсутствия.
3. Для отсутствующих scapula/radius/ulna/fibula/patella не назначать замену автоматически. Каждое решение должно иметь анатомическое обоснование и отдельный статус review.
4. Получить surface landmarks на официальном MHR LOD0: origin, insertion, сторона, локальная система координат, world coordinates, projection distance, confidence, источник и reviewer.
5. Проверить преобразования координат с учётом rotation и bind pose на disposable duplicate.
6. Сравнить skin weights и деформацию до/после; исходные FBX, bind pose и веса не изменять.
7. Только после независимого визуального и технического review рассматривать включение деформации. UE 5.6 native Editor validation остаётся отдельным gate.

## Статус

- Архивные определения мышц/сухожилий: инвентаризированы.
- Наличие готовой геометрии: не подтверждено; в архиве готовых mesh assets нет.
- Совместимость анатомических сегментов: частичная, есть отсутствующие кости и упрощения.
- Surface landmarks: не откалиброваны.
- Runtime deformation: должна оставаться выключенной.
- Перенос Skin Weights: не выполнять.
- Исходный MHR rig, bind pose и skin weights: сохранять без изменений.


## Дополнительный аудит архива anatomy-v2 (2026-12-14)

Проверен отдельный пользовательский архив `AutoMindAI-мышцы икостиanatomy-v2.zip`. Он содержит самостоятельную справочную модель `assets/anatomy_reference_model.json`; это другой набор данных, его нельзя объединять по количествам с предыдущим архивом 134/126.

Фактическая структура anatomy-v2:

- 56 записей костей; имя кости хранится в поле `name`, а не в поле `id`.
- 55 суставов с уникальными идентификаторами.
- 218 мышечных записей с уникальными идентификаторами.
- 198 сухожильных записей с уникальными идентификаторами.
- Единицы: длина — сантиметры, углы — градусы.
- Система координат: `+Z` вверх, `-Y` вперёд, `X` поперёк тела, левая сторона — `-X`.
- Заявленная доказательная база — инженерные пропорции Drillis-Contini/Winter и диапазоны AAOS/Norkin-White; сам набор прямо помечен как не прошедший медицинскую валидацию.

Проверка ссылочной целостности архива прошла: все суставы ссылаются на существующие кости; origin/insertion всех мышц ссылаются на существующие кости; crossed-joints ссылаются на существующие суставы; сухожилия ссылаются на существующие мышцы и кости. Проверено 416 именованных OBJ-объектов прокси-геометрии (218 мышечных и 198 сухожильных).

SHA-256 исходного JSON: `91d6b5b2a74eb3eebf537599599c9cbca41a427b4f3f86bce0c03a63eef7069d`.

### Ограничения передачи в репозиторий

Этот PR фиксирует аудит и безопасный статус данных, но **не импортирует JSON/OBJ в runtime и не объявляет их production assets**. В текущем GitHub main уже присутствуют каталог из 21 описания мышц, 26 coarse MHR bindings и 47-entry mapping contract; дублировать их нельзя.

До добавления полного JSON/OBJ набора необходимо отдельно подтвердить происхождение и лицензию именно этих файлов, а также воспроизводимо перенести исходные байты в репозиторий. До этого момента данные anatomy-v2 считаются проверенными локально по структуре, но не включёнными в GitHub.

### Условия следующего этапа

1. Зафиксировать точный источник, лицензию, авторство и разрешение на распространение JSON и OBJ.
2. Добавить reference dataset отдельными файлами, не изменяя `assets/mhr_126_bone_catalog_ru.json`, `assets/mhr_126_muscle_bindings.json`, MHR FBX, bind pose и skin weights.
3. Проверить размеры, SHA-256 и ссылки на кости/суставы/мышцы/сухожилия в CI.
4. Импортировать OBJ только в отдельную Blender reference collection; не привязывать к MHR-126 и не включать runtime deformation.
5. Отдельно выполнить визуальный осмотр, проверку масштаба и координат, а затем — тесты на disposable copy.


### Повторная проверка геометрии OBJ и происхождения

Дополнительная проверка исходного OBJ выполнена без привязки к MHR:

- 416 уникальных object/group names; множества имён полностью совпадают с 218 muscle IDs и 198 tendon IDs из JSON.
- 18 864 вершины и 31 072 полигона.
- Невалидных/нечисловых координат вершин и ссылок полигонов на отсутствующие вершины не обнаружено.
- В справочной иерархии костей одна корневая кость `pelvis`, циклов родительских связей нет, сегментов нулевой длины нет.
- В ZIP найден `third_party/open_anatomy/ATTRIBUTION.md`; его область действия относится к перечисленным Open Anatomy 3D источникам и не подтверждает лицензию отдельного anatomy-v2 JSON/OBJ.

OBJ прямо помечает себя как proxy geometry: прямые линии действия с круглыми сечениями, без медицинской валидации и визуальной проверки. Поэтому совпадение имён и корректность топологии не подтверждают анатомическую форму, мышечный объём, направление волокон, wrapping сухожилий или пригодность для деформации.

**Исправление формулировки идентификаторов:** у записей костей ключ — `name`; уникальность проверяется по 56 значениям `name`. Поле `id` для костей в этой схеме отсутствует. У суставов, мышц и сухожилий используются уникальные `id`.


### Уточнение по атрибуции ZIP

Повторный полный поиск по ZIP обнаружил `third_party/open_anatomy/ATTRIBUTION.md`. Этот файл относится к Open Anatomy 3D и перечисленным там BodyParts3D / HuBMAP / MakeHuman источникам, с лицензией CC BY 4.0 и pinned upstream commit. Он **не подтверждает автоматически** лицензию или происхождение `assets/anatomy_reference_model.json` и `assets/anatomy/reference_muscle_proxies.obj`: область действия атрибуции на эти два файла не указана. Поэтому статус прав на anatomy-v2 JSON/OBJ остаётся `UNVERIFIED — SCOPE REVIEW REQUIRED`, а не «в ZIP вообще нет атрибуции».


### Дополнительный аудит фактического покрытия мышц в текущем main

Проверены непосредственно файлы текущей ветки `main`:

- `assets/mhr_126_bone_catalog_ru.json`
- `assets/mhr_126_muscle_bindings.json`
- `assets/avatar_anatomy_reference.json`

Результат структурной сверки:

- Каталог канонического MHR содержит 126 костей; поле `expected_bone_count` также равно 126.
- Каталог описаний анатомии содержит 21 группу мышц. Это текстовые справочные описания, а не геометрия и не координаты креплений.
- MHR binding-файл содержит 26 записей: 12 левых, 12 правых и 2 срединные.
- Все 26 записей имеют статус `coordinates_pending_surface_landmark_review`.
- Все имена костей в `segment_bones` разрешаются в каноническом каталоге MHR; неразрешённых ссылок не найдено.
- Записи охватывают 18 уникальных MHR-костей.
- Файл binding прямо ограничивает назначение записей приблизительным покрытием сегментов; это не origins, insertions, entheses, суставные центры или откалиброванные точки.

При сопоставлении по смысловым названиям 26 coarse-записей покрывают 11 из 21 групп каталога описаний: deltoid, biceps brachii, triceps brachii, pectoralis major, latissimus dorsi, gluteus maximus, quadriceps femoris, hamstrings, gastrocnemius, tibialis anterior и rectus abdominis (последняя группа представлена двумя срединными записями upper/lower).

В каталоге описаний пока не имеют отдельной соответствующей coarse binding-записи следующие 10 групп: supraspinatus, infraspinatus, teres minor, subscapularis, brachialis, brachioradialis, external oblique, gluteus medius, iliopsoas и soleus. Дополнительно binding-файл содержит общие группы сгибателей и разгибателей предплечья, для которых в 21-записном каталоге нет отдельных одноимённых групп.

Это сравнение является инвентаризацией покрытия по идентификаторам и смысловым названиям, а не анатомическим подтверждением. Нельзя автоматически выводить attachment points из сегментного покрытия. До калибровки landmarks и визуального review все 26 записей остаются справочными, runtime deformation выключена, skin weights и исходный MHR не изменяются.

**Следующий технический этап:** построить отдельную проверяемую матрицу coverage для каждой мышцы с раздельными полями: наличие описания, наличие coarse binding, MHR-сегменты, наличие surface landmarks, источник анатомического подтверждения, статус reviewer. Отсутствие binding не должно автоматически создавать новую запись или назначать ближайшую кость.


### Матрица анатомических прикреплений каталога AutoMindAI (2026-12-14)

Матрица сформирована непосредственно из `assets/avatar_anatomy_reference.json` ветки `main` (21 запись) и сверена с `assets/mhr_126_muscle_bindings.json` ветки `main` (26 coarse-записей). Формулировки origin/insertion ниже сохранены из исходного JSON; это справочные описания, не координаты и не независимо подтверждённые энтезисы. Не добавлялись придуманные локальные координаты или точки поверхности.

| ID | Группа | Начало (origin, как в каталоге) | Прикрепление (insertion, как в каталоге) | Существующие coarse MHR записи | Источник в каталоге |
|---|---|---|---|---|---|
| `pectoralis_major` | Pectoralis major | Medial clavicle; sternum; costal cartilages of upper ribs; aponeurotic contribution from external oblique. | Lateral lip of the intertubercular sulcus of the humerus. | PectoralisMajor_L: c_spine3, l_uparm; PectoralisMajor_R: c_spine3, r_uparm | `openstax_upper_limb` |
| `latissimus_dorsi` | Latissimus dorsi | Spinous processes of lower thoracic and lumbar vertebrae via thoracolumbar fascia; iliac crest; lower ribs; variable scapular contribution. | Floor of the intertubercular sulcus of the humerus. | LatissimusDorsi_L: c_spine0, l_uparm; LatissimusDorsi_R: c_spine0, r_uparm | `openstax_upper_limb` |
| `deltoid` | Deltoid | Lateral third of clavicle; acromion; spine of scapula. | Deltoid tuberosity of humerus. | Deltoid_L: l_clavicle, l_uparm; Deltoid_R: r_clavicle, r_uparm | `openstax_upper_limb` |
| `supraspinatus` | Supraspinatus | Supraspinous fossa of scapula. | Superior facet of greater tubercle of humerus. | Нет отдельной записи | `openstax_upper_limb` |
| `infraspinatus` | Infraspinatus | Infraspinous fossa of scapula. | Middle facet of greater tubercle of humerus. | Нет отдельной записи | `openstax_upper_limb` |
| `teres_minor` | Teres minor | Lateral border of scapula. | Inferior facet of greater tubercle of humerus. | Нет отдельной записи | `openstax_upper_limb` |
| `subscapularis` | Subscapularis | Subscapular fossa on anterior surface of scapula. | Lesser tubercle of humerus. | Нет отдельной записи | `openstax_upper_limb` |
| `biceps_brachii` | Biceps brachii | Long head: supraglenoid tubercle; short head: coracoid process of scapula. | Radial tuberosity and bicipital aponeurosis. | BicepsBrachii_L: l_uparm, l_lowarm; BicepsBrachii_R: r_uparm, r_lowarm | `openstax_forearm` |
| `brachialis` | Brachialis | Distal half of anterior humerus. | Coronoid process and tuberosity of ulna. | Нет отдельной записи | `openstax_forearm` |
| `triceps_brachii` | Triceps brachii | Long head: infraglenoid tubercle; lateral and medial heads: posterior humerus on respective sides of radial groove. | Olecranon of ulna via common tendon. | TricepsBrachii_L: l_uparm, l_lowarm; TricepsBrachii_R: r_uparm, r_lowarm | `openstax_forearm` |
| `brachioradialis` | Brachioradialis | Lateral supracondylar ridge of distal humerus. | Distal radius near styloid process. | Нет отдельной записи | `openstax_forearm` |
| `rectus_abdominis` | Rectus abdominis | Pubic crest and pubic symphysis. | Xiphoid process and costal cartilages of ribs 5–7. | RectusAbdominis_Upper: c_spine3, c_spine1; RectusAbdominis_Lower: c_spine1, root | `openstax_muscular_system` |
| `external_oblique` | External oblique | External surfaces of lower ribs. | Linea alba, pubic tubercle and anterior iliac crest. | Нет отдельной записи | `openstax_muscular_system` |
| `gluteus_maximus` | Gluteus maximus | Posterior ilium; dorsal sacrum and coccyx; associated sacrotuberous ligament. | Iliotibial tract and gluteal tuberosity of femur. | GluteusMaximus_L: root, l_upleg; GluteusMaximus_R: root, r_upleg | `openstax_lower_limb` |
| `gluteus_medius` | Gluteus medius | External surface of ilium between gluteal lines. | Lateral surface of greater trochanter. | Нет отдельной записи | `openstax_lower_limb` |
| `iliopsoas` | Iliopsoas | Psoas major: bodies/discs and transverse processes of lumbar vertebrae; iliacus: iliac fossa. | Lesser trochanter of femur via common tendon. | Нет отдельной записи | `openstax_lower_limb` |
| `quadriceps_femoris` | Quadriceps femoris | Rectus femoris: anterior inferior iliac spine and superior acetabular rim; vasti: femoral shaft and linea aspera regions. | Patella via quadriceps tendon, then tibial tuberosity via patellar ligament. | Quadriceps_L: l_upleg, l_lowleg; Quadriceps_R: r_upleg, r_lowleg | `openstax_lower_limb` |
| `hamstrings` | Hamstrings | Primarily ischial tuberosity; short head of biceps femoris originates from linea aspera and lateral supracondylar line. | Biceps femoris to head of fibula; semitendinosus and semimembranosus to proximal medial tibia. | Hamstrings_L: root, l_lowleg; Hamstrings_R: root, r_lowleg | `openstax_lower_limb` |
| `gastrocnemius` | Gastrocnemius | Medial and lateral femoral condyles. | Posterior calcaneus via calcaneal (Achilles) tendon. | Gastrocnemius_L: l_lowleg, l_foot; Gastrocnemius_R: r_lowleg, r_foot | `openstax_lower_limb` |
| `soleus` | Soleus | Posterior proximal fibula and soleal line/medial border of tibia. | Posterior calcaneus via calcaneal tendon. | Нет отдельной записи | `openstax_lower_limb` |
| `tibialis_anterior` | Tibialis anterior | Lateral condyle and proximal lateral tibia; interosseous membrane. | Medial cuneiform and base of first metatarsal. | TibialisAnterior_L: l_lowleg, l_foot; TibialisAnterior_R: r_lowleg, r_foot | `openstax_lower_limb` |

**Ограничения интерпретации:**

- 11 групп из 21 имеют смысловое соответствие coarse-записям. Эти записи указывают лишь приблизительные сегменты MHR, не анатомические точки начала/прикрепления.
- 10 групп не имеют отдельной coarse-записи: supraspinatus, infraspinatus, teres minor, subscapularis, brachialis, brachioradialis, external oblique, gluteus medius, iliopsoas, soleus.
- Сопоставления предплечья требуют особой осторожности: у MHR нет отдельных radius/ulna, а общие flexors/extensors не заменяют индивидуальные мышечные траектории.
- Плечевой пояс: MHR не содержит отдельной scapula; поэтому четыре мышцы rotator cuff нельзя привязать к clavicle или humerus по принципу ближайшей кости. Нужен отдельный auxiliary anatomical reference и landmark review.
- Quadriceps: в описании указана patella и patellar ligament, но отдельной patella-кости в MHR нет. Нельзя сводить весь путь к одной кости бедра/голени.
- Hamstrings: группа объединяет три мышцы с разными дистальными прикреплениями; их нельзя представлять одной общей точкой.
- Iliopsoas: объединяет psoas major и iliacus; для точной геометрии нужны раздельные головки/пути, несмотря на общую группу в каталоге.
- Для каждой строки surface landmarks остаются `NOT_CALIBRATED`, независимый анатомический reviewer не назначен. Все координаты должны быть получены из проверяемых 3D-источников и откалиброваны относительно конкретного MHR LOD0, а не вычислены из названий костей.

**Источники, указанные в исходном каталоге:** OpenStax Anatomy & Physiology 2e, разделы 11.5 (плечевой пояс и верхняя конечность), 11.6 (тазовый пояс и нижняя конечность), 11.1 (архитектура мышц и сухожилия). Ссылки: `https://openstax.org/books/anatomy-and-physiology-2e/pages/11-5-muscles-of-the-pectoral-girdle-and-upper-limbs`, `https://openstax.org/books/anatomy-and-physiology-2e/pages/11-6-appendicular-muscles-of-the-pelvic-girdle-and-lower-limbs`, `https://openstax.org/books/anatomy-and-physiology-2e/pages/11-1-interactions-of-skeletal-muscles-their-fascicle-arrangement-and-their-lever-systems`.

**Следующий этап:** сопоставить каждую исходную точку с реальными анатомическими поверхностями в лицензированном 3D-наборе Visible Human Female/Lower Extremities, затем отдельно проверить трансформацию в координаты MHR на disposable duplicate. До этого не создавать production attachments и не включать runtime deformation.


### Проверка внешних 3D-источников для калибровки (2026-12-14)

Проверены первичные страницы источников, а не только поисковые сниппеты.

#### 1. University of Denver — Visible Human lower-extremity geometries

Официальная страница проекта: https://digitalcommons.du.edu/visiblehuman/ ; DOI страницы: https://doi.org/10.56902/COB.vh.2022.0 ; публикация набора: Andreassen et al., Scientific Data (2023), DOI 10.1038/s41597-022-01905-2.

Подтверждённые возможности набора:

- 3D-геометрии получены сегментацией cryosection Visible Human Female и Male.
- На каждый половой образец заявлены 76 отдельных геометрий мышц (38 типов мышц с обеих сторон), 28 костей, 16 хрящей, 8 связок и 2 жировых компонента.
- Доступны исходные STL, сглаженные и финальные STL, а также segmentation masks/label maps для проверки в 3D Slicer.
- Лицензия на странице набора: Creative Commons Attribution 4.0 International (CC BY 4.0).
- Авторы отмечают, что сегментация выполнялась вручную и в неоднозначных местах границы тканей могли требовать субъективных решений. Поэтому mesh — проверяемая геометрическая ссылка, но не автоматически эталонная точка энтезиса.

Для текущего каталога особенно полезно подтверждённое наличие отдельных моделей: biceps femoris long/short, gastrocnemius medial/lateral, gluteus maximus/medius, iliacus, psoas major, rectus femoris, semimembranosus, semitendinosus, soleus, tibialis anterior, vastus intermedius/lateralis/medialis. В списке также есть patella, tibia, fibula, pelvis и femur. Это закрывает часть пробелов по нижней конечности и позволяет проверить раздельные головки/мышцы вместо укрупнённых групп.

Ограничение: этот набор охватывает pelvis-to-ankle, а не плечевой пояс, предплечье и грудную клетку. Он не может служить источником координат для всех 21 групп. Для Visible Human Female final STL заявлен архив около 87.8 MB (распакованный объём около 117 MB); исходные и segmentation-mask наборы значительно крупнее. Следующий безопасный шаг — скачать только финальные STL правой/левой стороны и metadata, не весь медицинский том.

#### 2. NLM Visible Human Project

Официальная страница NLM: https://www.nlm.nih.gov/research/visible/visible_human.html . NLM указывает, что данные Visible Human являются публично доступными; с 2019 года отдельная лицензия для доступа к набору не требуется. Female cryosection содержит 5,189 изображений с интервалом 0.33 mm. Это исходные cross-sectional изображения, а не готовые индивидуальные мышечные поверхности. Для настоящего проекта предпочтительнее использовать уже сегментированные и описанные University of Denver модели нижней конечности, а NLM — как дополнительный исходный визуальный материал.

#### 3. Z-Anatomy — полный анатомический охват

Официальная лицензия репозитория: https://github.com/Z-Anatomy/Models-of-human-anatomy/blob/master/License.txt . Репозиторий разрешает получать, распространять и создавать производные наборы, но требует атрибуцию и ShareAlike: производные данные должны распространяться под CC BY-SA 4.0. Это важное отличие от CC BY 4.0 у набора University of Denver.

Z-Anatomy подходит как второй источник для мышц туловища, плечевого пояса, верхней конечности, костей, связок и анатомических областей прикрепления. Перед импортом нужно закрепить конкретный release/commit и проверить лицензии всех отдельных моделей: в upstream notice указаны также сторонние компоненты с ограничениями CC BY-NC-SA 4.0 и CC BY-NC 4.0. Поэтому нельзя автоматически объявлять весь экспортированный пакет пригодным для коммерческого AutoMindAI.

#### Решение по источникам

- Нижняя конечность: приоритет — University of Denver Visible Human Female final STL + соответствующие metadata/segmentation masks (CC BY 4.0), с сохранением атрибуции и исходных идентификаторов.
- Туловище и верхняя конечность: Z-Anatomy как геометрический и attachment-area reference, только после фиксации версии и проверки лицензии каждой используемой структуры; производные файлы подчиняются CC BY-SA 4.0.
- NLM Visible Human: дополнительная проверка срезов и формы тканей; не считать исходные срезы готовыми muscle meshes.
- Никакие внешние меши пока не импортированы в MHR, не привязаны к 126 костям и не включены в runtime. Координаты landmarks не вычислялись и не выдумывались.

#### План следующего технического шага

1. Скачать из University of Denver только final STL и metadata для правой/левой нижней конечности; записать URL, дату получения, SHA-256, лицензию и attribution.
2. Импортировать копии в отдельную Blender collection `REFERENCE_VISIBLE_HUMAN_LOWER_LIMB`; исходные файлы не редактировать.
3. Проверить единицы, оси, handedness, origin и scale по metadata; не совмещать с MHR до вычисления и документирования transform.
4. Составить список пар «анатомическая мышца — source mesh — side — source bone — origin region — insertion region — confidence — reviewer». Для объединённых групп (quadriceps, hamstrings, iliopsoas, gastrocnemius) сохранить индивидуальные составляющие.
5. Только после этого строить landmark candidates на disposable MHR duplicate; проверять расстояние проекции до поверхности и ручное совпадение в Blender. Bind pose, FBX и skin weights оригинального MHR остаются неизменными.


### Точная сверка Visible Human Female: покрытие нижней конечности

Проверена официальная запись набора Visible Human Female (University of Denver, DOI 10.56902/COB.vh.2022.1) и её опубликованные таблицы Data Records. Ниже фиксируется только то, что явно перечислено на странице набора; наличие геометрии не означает, что координаты прикреплений уже извлечены или привязаны к MHR.

**Доступные форматы и размеры:**

- Final 3D STL Models: ZIP 87.8 MB, распакованный объём около 117 MB.
- Smoothed 3D STL Models: ZIP 173.0 MB.
- Original 3D STL Models: ZIP 506.2 MB.
- Metadata: 55 KB.
- Final 3D Models прошли визуальную проверку на острые края и обработку перекрытий; исходные segmentation masks доступны отдельно для проверки границ.
- Лицензия записи: CC BY 4.0. Источник указывает, что сегментация выполнялась вручную и в неоднозначных местах могла требовать субъективных решений.

**Опубликованные 38 типов мышц (по две стороны, 76 геометрий на образец):** adductor brevis, adductor longus, adductor magnus, biceps femoris long, biceps femoris short, extensor digitorum longus, extensor hallucis longus, flexor digitorum longus, flexor hallucis longus, gastrocnemius lateral, gastrocnemius medial, gluteus maximus, gluteus medius, gluteus minimus, gracilis, iliacus, inferior gemellus, obturator externus, obturator internus, pectineus, peroneus longus, piriformis, plantaris, popliteus, psoas major, quadratus femoris, rectus femoris, sartorius, semimembranosus, semitendinosus, soleus, superior gemellus, tensor fasciae latae, tibialis anterior, tibialis posterior, vastus intermedius, vastus lateralis, vastus medialis.

**Опубликованные костные геометрии:** coccyx, sacrum, pelvis (ischium + ilium + pubis), femur, patella, tibia, fibula, talus, calcaneus, navicular, cuboid, lateral/intermediate/medial cuneiforms, phalanges/metatarsals/tarsals. Нижние конечности представлены раздельно справа и слева.

#### Прямое покрытие 21-группового каталога AutoMindAI

| Группа AutoMindAI | Опубликованные Visible Human структуры | Статус соответствия |
|---|---|---|
| gluteus_maximus | Gluteus Maximus | Прямое по названию |
| gluteus_medius | Gluteus Medius | Прямое по названию |
| iliopsoas | Iliacus + Psoas Major | Две отдельные составляющие; не объединять mesh заранее |
| quadriceps_femoris | Rectus Femoris + Vastus Intermedius/Lateralis/Medialis | Четыре отдельные мышцы; сохранять раздельно |
| hamstrings | Biceps Femoris Long/Short + Semimembranosus + Semitendinosus | Четыре отдельных компонента; сохранить разные прикрепления |
| gastrocnemius | Gastrocnemius Medial/Lateral | Две головки |
| soleus | Soleus | Прямое по названию |
| tibialis_anterior | Tibialis Anterior | Прямое по названию |
| external_oblique | Нет в списке lower-extremity | В этом наборе отсутствует |
| pectoralis_major, latissimus_dorsi, deltoid, rotator cuff, biceps_brachii, brachialis, triceps_brachii, brachioradialis, rectus_abdominis | Нет в списке lower-extremity | Нужен отдельный источник для туловища/верхней конечности |

**Ограничения:** Visible Human lower-extremity не содержит мышц стопы/голени полного набора всех 21 групп? На странице перечислены отдельные мышцы голени и стопы, но не все мышцы стопы и не вся анатомия верхней конечности. Набор не содержит scapula, radius, ulna или clavicle, поскольку это геометрии от таза до лодыжки. Не переносить его координаты на MHR без отдельного transform/landmark процесса.

#### Статус получения файлов в текущем рабочем сеансе

Официальная запись и ссылки на загрузку проверены. Попытка получить ZIP непосредственно в текущей вычислительной среде не удалась из-за отсутствия сетевого DNS-доступа из контейнера; поэтому ZIP не считается загруженным, SHA-256 не заявляется, Blender import не выполнялся. Следующий реальный шаг после предоставления файла в чат/Dropbox либо восстановления сетевого доступа — сверить ZIP по опубликованному набору, распаковать только final STL и metadata, записать фактический SHA-256, проверить состав файлов и импортировать копии в отдельную Blender reference collection.

**Источник:** Andreassen et al., “Three Dimensional Lower Extremity Musculoskeletal Geometry of the Visible Human Female and Male”, Scientific Data 10, 34 (2023), DOI 10.1038/s41597-022-01905-2; Visible Human Female record DOI 10.56902/COB.vh.2022.1. Страница набора: https://digitalcommons.du.edu/visiblehuman/1/.


### Фактическая проверка полученного Visible Human Female Final STL ZIP (2026-12-14)

Получен от пользователя архив `Final 3D STL Models-stl.zip`. Проверен непосредственно ZIP, без изменения исходных STL.

- Размер ZIP: 92,019,989 байт.
- SHA-256 ZIP: `9886eda040f6087bbb65182530f8bd262be456f366b155025c12b3dc56da774e`.
- В архиве 128 STL: 76 muscle, 28 bone, 16 cartilage, 8 ligament.
- Мышечные STL представлены 38 файлами в каталоге Left и 38 файлами в каталоге Right.
- Сторонние каталоги содержат 65 файлов Left и 63 файла Right. Coccyx и sacrum находятся только в Left; это следует трактовать как хранение срединных объектов в одном каталоге, а не как анатомическую односторонность.
- 126 STL имеют бинарный формат, 2 STL — ASCII. Два ASCII-файла — правые `BicepsFemorisLongHead` и `BicepsFemorisShortHead`.
- Во всех 126 бинарных STL проверено 2,306,858 треугольников: координаты вершин конечны, вырожденных треугольников с нулевой площадью не обнаружено.
- Два ASCII STL прочитаны отдельно: 17,434 и 11,098 треугольников; координаты и связность чтения подтверждены, но обе сетки не замкнуты (watertight=false).
- В ZIP не найден файл metadata. Поэтому единицы измерения, оси, handedness, origin и точный transform по одному этому ZIP не подтверждены. Координатный диапазон STL нельзя считать подтверждением миллиметров или сантиметров без metadata.
- Обнаружено несовпадение нейминга между сторонами: Left содержит `BicepsFemorisLong` и `BicepsFemorisShort`, Right — `BicepsFemorisLongHead` и `BicepsFemorisShortHead`. Это нужно разрешить по первоисточнику/segmentation masks, не переименовывать автоматически.
- Наименования имеют орфографические варианты: `Illiacus`, `QuadratisFemoris`, `Semitendonosus` встречаются в именах STL; не исправлять их без таблицы соответствия upstream.
- Набор включает отдельные модели gluteus maximus/medius/minimus, iliacus, psoas major, rectus femoris, vastus intermedius/lateralis/medialis, biceps femoris long/short, semimembranosus, semitendinosus, gastrocnemius medial/lateral, soleus и tibialis anterior. Это подтверждает геометрическое наличие перечисленных структур, но не координаты их origins/insertions.

#### Решение после проверки файла

1. ZIP соответствует ожидаемой категории Final STL по структуре и числу файлов, однако отсутствие metadata оставляет transform и единицы неопределёнными.
2. До получения metadata нельзя выполнять совмещение с MHR, масштабирование к росту 175 см, вычисление surface landmarks или экспорт attachments.
3. Следующий безопасный шаг — получить опубликованный metadata-файл и, если нужны точные границы сегментации, соответствующие segmentation masks. Затем выполнить отдельный read-only импорт копий в Blender collection `REFERENCE_VISIBLE_HUMAN_LOWER_LIMB`.
4. Оригинальные STL, MHR-126, FBX, bind pose, skin weights и face system не изменялись. Runtime deformation остаётся выключенной; перенос весов не выполнялся.


### Фактическая проверка загруженного Metadata ZIP (2026-12-14)

Получен архив `MetaData (1).zip`. SHA-256 архива: `520a06cd4e54b887d937450868e27fa22f93fb79782a6751af0e19c15bdab755`. Внутри 11 записей: два README и восемь XLSX-таблиц данных (плюс каталоги).

**Лицензия и происхождение.** `MetaData/README.txt` прямо указывает Center for Orthopaedic Biomechanics, University of Denver; исходные Visible Human Female/Male cryosections; Creative Commons Attribution 4.0 International. README просит цитировать Andreassen et al., Scientific Data (2023), DOI 10.1038/s41597-022-01905-2, и Andreassen et al., arXiv:2209.06948; полный dataset DOI 10.56902/COB.vh.2022.0. Данные предоставлены “as is”, без гарантии пригодности.

**Подтверждённые единицы:**
- Volume Data: объём геометрий в `mm^3`.
- Overclosure Data: максимальные пересечения поверхностей в `mm`.
- Overclosure README уточняет: значение 1000 mm означает, что для части поверхности потребовалась ручная коррекция из-за ошибок исходной сглаженной поверхности; фактическое пересечение в этих областях было не менее 0.1 mm.

**Состав таблиц объёмов:**
- VHFL Final: 65 геометрий — 38 muscle, 15 bone, 12 other.
- VHFL Initial: 65 геометрий — 38 muscle, 15 bone, 12 other.
- VHFR Final: 63 геометрии — 38 muscle, 13 bone, 12 other.
- VHFR Initial: 63 геометрии — 38 muscle, 13 bone, 12 other.
- Следовательно, таблицы подтверждают 38 мышечных геометрий на каждую сторону. Различие количества bone-строк (15 слева, 13 справа) согласуется с размещением срединных объектов в одном из наборов, но само по себе не доказывает конкретное правило для каждого файла.

**Состав таблиц overclosure:**
- Left: 108 пар геометрий; максимальное записанное пересечение 7.0953 mm; 82 значения выше 0.1 mm; значений 1000 mm нет.
- Right: 113 пар; максимальное значение 1000 mm; 81 значение выше 0.1 mm; 21 строка с 1000 mm. Согласно README, эти 21 значения отмечают области, где авторы вручную корректировали сглаженную поверхность; их нельзя трактовать как точное физическое проникновение на 1000 mm.

**Что Metadata НЕ подтверждает:** в архиве нет таблицы координат вершин, осей, handedness, origin, единиц линейных координат STL или матрицы преобразования между Visible Human и MHR. Наличие объёмов в mm^3 и пересечений в mm не устанавливает систему координат самих STL. Поэтому единицы/оси/масштаб координатной геометрии остаются `UNVERIFIED`; совмещение с MHR, масштабирование к росту 175 cm и landmark projection пока запрещены.

**Следующий технический gate:** получить у источника или из полной документации dataset явное описание STL coordinate frame, linear units, origin и ориентации; затем read-only импортировать копии в отдельную Blender collection и сопоставить bounding boxes/объёмы с metadata. Только после проверки transform рассматривать surface landmark candidates. Не менять исходные STL, MHR-126, FBX, bind pose, skin weights и face system; runtime deformation выключена.


### Проверка линейного масштаба STL по metadata volumes (2026-12-14)

После получения Metadata ZIP выполнено прямое численное сопоставление объёмов геометрий STL с опубликованными значениями `Volume (mm^3)`.

Метод:
1. Прочитан бинарный/ASCII STL без изменения координат.
2. Для замкнутых треугольных поверхностей вычислен абсолютный mesh volume.
3. Сопоставлены одноимённые STL-файлы с соответствующими строками VHFL/VHFR Final volumes.
4. Сравнение выполнено на исходных числах, без применения scale factor.

Примеры точного совпадения:
- Left Calcaneus: STL 69,686.64460841024; metadata 69,686.64460829331 mm³.
- Left Coccyx: STL 2,948.3825956420746; metadata 2,948.3825958868038 mm³.
- Left Cuboid: STL 12,719.271554333389; metadata 12,719.271554346496 mm³.
- Left Femur: STL 455,708.14828858903; metadata 455,708.14828855597 mm³.

Совпадение на нескольких независимых замкнутых объектах с погрешностью округления подтверждает, что координатная геометрия STL численно выражена в миллиметровом масштабе (mm), поскольку её объём непосредственно совпадает с опубликованными mm³. Это сильнее простого предположения по типичному размеру модели.

**Что это доказывает и чего не доказывает:**
- Линейный масштаб координат STL: подтверждён как mm по объёмам.
- Оси X/Y/Z, handedness, анатомическое направление осей, origin и world transform: по STL + текущим XLSX metadata не определены.
- Нельзя назначать оси Blender или выполнять совмещение с MHR только на основании совпадения объёмов.
- Для ориентации требуется исходный aligned image/segmentation volume с его spatial metadata (например, MHD/Nrrd/DICOM direction, origin, spacing) либо официальное описание авторов набора. Paper описывает создание offsets из исходных Cartesian image coordinates и регистрацию областей, но не публикует в доступном описании готовую STL-to-MHR transform matrix.

**Безопасный вывод:** для локального анализа размеров можно считать STL coordinates в mm. Для ориентации пока использовать нейтральную импортную систему без поворота/отражения и не фиксировать её как anatomical frame. Перед landmark projection и MHR registration получить пространственные metadata сегментаций/сканов.


### Следующий источник пространственной ориентации: aligned scans и segmentation masks

Проверена официальная страница набора Visible Human Female в Digital Commons Университета Денвера и статья авторов (Andreassen et al., Scientific Data, 2023; DOI 10.1038/s41597-022-01905-2).

Авторы указывают:
- исходные cryosection/CT volumes были загружены и обработаны в ScanIP;
- offsets создавались с использованием исходных Cartesian coordinates;
- segmentation masks экспортировались в MHD, затем объединялись в NRRD для 3D Slicer;
- доступны aligned cryosection DICOM, aligned scans, original segmentation masks + aligned scans (MHD), а также segmentation masks в NRRD/3D Slicer;
- final STL являются экспортированными поверхностями после remeshing/smoothing и устранения overclosure.

Это устанавливает правильный путь к пространственной системе: использовать согласованные исходные volume/segmentation данные и их header metadata, а не угадывать ориентацию по STL. MHD/NRRD/DICOM могут содержать spacing, origin и direction/orientation, необходимые для восстановления координат; фактические значения должны быть прочитаны из конкретных файлов.

**Ограничение:** сама статья не приводит готовую матрицу STL-to-MHR и не задаёт в доступном тексте явную пару «ось X/Y/Z = анатомическое направление». Поэтому ориентация STL пока остаётся неподтверждённой. Нельзя зеркалить, вращать или размещать эти модели относительно MHR на основании только публикации.

Официальный источник данных: Digital Commons @ University of Denver, Visible Human Female, DOI 10.56902/COB.vh.2022.1. Статья: Andreassen et al., Scientific Data 10, 34 (2023), DOI 10.1038/s41597-022-01905-2.

**Следующий необходимый входной файл:** aligned segmentation mask (предпочтительно MHD + RAW или NRRD) для одной стороны/области, вместе с соответствующими header/data файлами. По ним можно извлечь пространственные параметры и сопоставить физические координаты с STL; затем проверить несколько костных ориентиров. До проверки этих параметров MHR и веса не трогать.

### Повторная проверка исходного ZIP anatomy-v2 (2026-12-15)

Повторно открыт именно пользовательский файл `AutoMindAI-мышцы икостиanatomy-v2.zip` из истории переписки. SHA-256 ZIP: `5a201c9a51f0cdcd9f750c21c814867bc107e0f00459e7b5f67a7275d46a65c9`; размер 2,905,099 байт. Архив содержит 1,242 записи; CRC-проверка прошла, абсолютных/../путей, зашифрованных записей и символьных ссылок не обнаружено.

Повторно проверены:
- `assets/anatomy_reference_model.json`: SHA-256 `91d6b5b2a74eb3eebf537599599c9cbca41a427b4f3f86bce0c03a63eef7069d`, 131,428 байт.
- `assets/anatomy/reference_muscle_proxies.obj`: SHA-256 `cef35b32263025eb9636e190097ecd8b81948da9f9a7a331ba9c6cc5bef2b86e`, 1,070,513 байт.

Повторная структурная проверка JSON/OBJ: 56 костей, 55 суставов, 218 мышц (109 левых и 109 правых), 198 сухожилий; один корень `pelvis`, неизвестных родителей, циклов, костей нулевой длины и ошибочных ссылок не найдено. Все векторы координат конечны; все origin/insertion ссылаются на существующие кости; crossed-joints, tendon-to-muscle и tendon-to-bone ссылки разрешаются. Все rest_length положительны и конечны. OBJ содержит 416 уникальных object/group names, точно соответствующих объединению 218 muscle IDs и 198 tendon IDs; 18,864 вершины, 31,072 грани, нечисловых координат, неверных индексов и дублирующихся имён не найдено.

**Ограничения, выявленные при чтении самих данных:**
- OBJ прямо помечен как proxy geometry: прямые линии действия с круглыми сечениями; файл прямо указывает, что медицинская валидация и визуальный review не выполнены. Совпадение ID и целостность сетки не подтверждают анатомическую форму, объём, направление волокон или корректную траекторию сухожилия.
- Фактическая схема muscle JSON содержит только `id`, `name`, `rest_length`, `max_contraction_ratio`, `pennation_deg`, `max_isometric_force_n`, `origin`, `insertion`, `crossed_joints`. В ней нет полей `action`, `region`, `depth`, `fiber_architecture` и `source_ids`, перечисленных в описании Stage 1. Это несоответствие документации и схемы; недостающие данные не следует выдумывать или автоматически заполнять.
- Единственный найденный файл лицензии/атрибуции — `third_party/open_anatomy/ATTRIBUTION.md`. Он явно распространяет CC BY 4.0 на перечисленные Open Anatomy 3D источники (BodyParts3D, HuBMAP и MakeHuman derivative), но не устанавливает отдельную лицензию/происхождение именно для `anatomy_reference_model.json` и `reference_muscle_proxies.obj`. Поэтому права на эти два файла остаются неустановленными.
- В JSON указано: единицы cm/deg; +Z up, -Y forward, X lateral, left = -X; нейтральная поза. Модель прямо обозначена как average-adult engineering reference и not medically validated. Это самостоятельный reference skeleton из 56 костей, а не MHR-126.

Никаких файлов из ZIP не добавлено в runtime или production assets. MHR-126, исходные FBX, bind pose, skin weights и facial rig не изменялись. Blender-импорт и визуальный осмотр OBJ в этой проверке не выполнялись.
