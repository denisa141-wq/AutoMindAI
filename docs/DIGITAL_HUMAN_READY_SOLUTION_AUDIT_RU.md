# Готовый цифровой человек для AutoMindAI — технический аудит и план внедрения

Дата: 2026-12-17
Статус: upstream-кандидаты проверены по открытым README/лицензиям; production-интеграция не заявляется до UE 5.6 compile и MHR regression.

## Решение

Не заменять текущего персонажа новым сторонним ригом. Базовый цифровой человек остаётся MetaHuman/MHR v1.0.1 LOD0 с canonical 126-bone skeleton, bind pose, morph targets и Skin Weights. Существующий Unreal 5.6 companion остаётся единственным runtime и единственным владельцем facial animation.

Самый короткий путь к реалистичному лицу — довести уже выбранный MetaHuman pipeline и испытать NVIDIA Audio2Face-3D как изолированный источник facial coefficients. Это не новый аватар и не новый session/transport stack: Audio2Face должен выдавать данные в существующий AutoMindAI adapter, а финальную запись кривых выполняет только текущий MHR face writer.

## Кандидаты

### 1. NVIDIA Audio2Face-3D — основной кандидат для facial performance

Upstream: https://github.com/NVIDIA/Audio2Face-3D

Официальные сведения:
- C++/Python SDK — MIT.
- Unreal Engine plugin 2.5 — MIT, целевые UE 5.5 и UE 5.6.
- Есть готовый MetaHuman mapping/sample.
- Модели имеют отдельные лицензии: Audio2Face weights обозначены NVIDIA Open Model; Audio2Emotion имеет custom terms, разрешающие применение только с Audio2Face.
- Поддерживает real-time или prerecorded audio, facial animation, jaw/tongue/eyes и emotion inference.

Решение: допустить к isolated UE 5.6 proof-of-concept. Не подключать его Live Link/face writer напрямую к production MetaHuman. Проверить локальный режим, модельную лицензию, latency, GPU/RAM и качество на русской речи.

План безопасного адаптера:
1. Подать PCM из существующего companion audio stream в отдельный experimental A2F provider.
2. Получить исходные A2F blendshape weights в отдельный immutable frame buffer.
3. Нормализовать/валидировать finite values, диапазон и timestamp; отбрасывать stale/out-of-order frames.
4. Сопоставить только подтверждённые имена каналов с текущей 72-coefficient MHR expression schema. Не угадывать соответствия и не подменять отсутствующие каналы нулями без явной policy.
5. Передавать итоговый кадр в существующий MhrExpressionRuntimeComponent / текущий face writer.
6. Отключать экспериментальный provider при timeout, invalid frame, model error или перегрузке; fallback — текущая facial/viseme pipeline.
7. Добавить тесты: mapping completeness, NaN/Inf, out-of-range, timestamp ordering, cancellation, provider failure, no double writer, 72-channel contract unchanged.

### 2. MetaHuman for Blender — основной authoring-инструмент, не runtime

Upstream: https://github.com/Mesh-Wrights/MetaHumanForBlender

- Поддерживает Blender 4.2+, MetaHuman import/export и RigLogic face workflow.
- Указана GPL-3.0-or-later.
- Это сторонний add-on; он не включает MetaHuman assets, DNA или textures. Для персонажа продолжают действовать условия Epic.

Решение: использовать как отдельный authoring tool после проверки GPL impact на распространение инструментов. Не копировать GPL код в C++/UE runtime и не включать add-on в installer без отдельной лицензионной оценки. Проверить экспорт/импорт на disposable копии, сравнить DNA, joints, morphs, skin weights и LOD. Production MHR не перезаписывать.

### 3. Ara 3D Gen — быстрый генератор дополнительных персонажей

Upstream: https://github.com/Jijjy/humanoid-maker

- Репозиторий описывает MIT code, CC0 MakeHuman base assets и export GLB/FBX/OBJ.
- Заявлены rigged human, facial blendshapes, visemes и animation library.
- Нужна проверка конкретной версии, зависимостей, ассетов и экспортного контракта.

Решение: годится для вторичных NPC, тестовых сцен и UI placeholders, но не как замена MHR: другой skeleton/rig/weights и нет доказанной совместимости с текущим MHR 126. Перед применением проверить реальный экспорт и лицензии motion clips отдельно.

### 4. ETH Zurich Interactive Avatars — research reference

https://gtc.inf.ethz.ch/research/digital-characters/interactive-avatars.html

Реалистичный mesh-based digital human на базе MetaHuman, performance capture, LLM, voice cloning и low-latency runtime. Полезен как reference для производственного пайплайна; не является готовым redistributable runtime package.

### 5. Полноценные альтернативные стеки — не переносить целиком

- Realtime_human: https://github.com/DuanHangyu/Realtime_human — browser/WebGL face-centric full stack, не Unreal/MHR body pipeline.
- UnrealVoiceAgent: https://github.com/pikeswe/UnrealVoiceAgent — UE 5.6 MetaHuman voice companion, но Linux/WSL2 ограничения и отдельный WebSocket/Live Link stack пересекаются с AutoMindAI.
- LLM MetaHuman: https://github.com/vinjn/llm-metahuman — MIT, но требует отдельной сборки Omniverse Audio2Face + UE; reference only.
- IAMX Unreal plugin: https://github.com/iamxlive/iamx-unreal-plugin — v1 alpha и внешняя IAMX service dependency; не подходит как автономный local-first runtime.
- VitruvianGodot: https://github.com/ibrews/VitruvianGodot — CC0, но Godot pipeline, не UE; можно рассматривать для отдельного renderer только если MetaHuman legal/runtime route станет невозможен.

## Интеграционные инварианты

- Qt/C++ host остаётся владельцем assistant state, permissions, memory, tools and diagnostics.
- Unreal companion остаётся единственным avatar presentation/runtime.
- Не добавлять второй WebSocket/session manager, microphone capture, conversation coordinator или face curve writer.
- Не менять существующие AvatarFaceAnimationComponent, FaceCurveDriverComponent, MhrExpressionRuntimeComponent без отдельного design review и regression tests.
- Не менять MHR-126 skeleton, hierarchy, bind pose, geometry, morph targets или Skin Weights ради внешнего проекта.
- Внешние риги и модели сначала импортировать в отдельную staging collection / disposable project.
- Проверять license каждого кода, plugin, model weight, dataset, motion clip, texture и character asset отдельно.

## Порядок внедрения

1. Получить зелёный baseline на UE 5.6 companion и MHR FBX audit.
2. Зафиксировать pinned commit/tag, license files, model terms, hashes и SBOM для NVIDIA A2F.
3. Создать experimental-only adapter/provider без production face ownership.
4. Провести UE 5.6 build и offline/streaming test на disposable MetaHuman copy.
5. Составить explicit 72-channel mapping table с coverage report; неизвестные каналы пометить unsupported.
6. Провести русские речевые прогоны: phoneme coverage, sync drift, latency p50/p95, CPU/GPU/VRAM, interruption/cancel.
7. Проверить MHR geometry/rig/weights hashes до и после теста.
8. Включать provider в production только после CI, visual acceptance и fallback tests.

## Критерии готовности

Интеграция считается готовой только если:
- UE 5.6 Windows build проходит;
- provider работает локально без внешнего облачного сервиса;
- mapping покрывает согласованный набор каналов без неявного remap;
- ровно один компонент пишет facial curves;
- нет изменений canonical MHR-126 rig, bind pose, morphs и weights;
- regression suite и real FBX audit проходят;
- лицензии кода, моделей и assets зафиксированы в notices/SBOM.

На момент этого аудита эти условия ещё не подтверждены. Поэтому документ фиксирует допущенный путь внедрения, но не объявляет A2F или Ara уже интегрированными в production.


## Уточнение по NVIDIA Audio2Face-3D и статус интеграции (17.12.2026)

Meta MHR v1.0.1 (126 костей) и Epic Games MetaHuman — разные системы. Готовая карта в примере NVIDIA UE-плагина заявлена для Epic MetaHuman; она не доказывает совместимость с Meta MHR-126.

Проверка официального NVIDIA SDK уточнила путь данных:
- Audio2Face формирует геометрию кожи/языка, положение челюсти и вращение глаз.
- Blendshape-веса получаются отдельным solver на основе предоставленной нейтральной геометрии и target poses. SDK не превращает произвольный геометрический кадр автоматически в наши 72 MHR коэффициента.
- Обучающий framework NVIDIA описывает ARKit как стандартный набор blendshape-каналов и допускает пользовательские наборы. Для AutoMindAI нужен проверенный solver output в ARKit-совместимый набор.
- C++ SDK имеет лицензию MIT; UE 5.6 plugin v2.5 заявлен MIT. Веса Audio2Face-3D v3.0 распространяются по NVIDIA Open Model License; Audio2Emotion использует отдельные условия, а часть обучающих данных ограничена evaluation use.
- Для сборки SDK указаны CUDA 12.8+, TensorRT 10.13+, Windows/Linux и Python 3.8–3.10; рекомендуется от 4 GB VRAM и 8 GB RAM. Эти требования необходимо сверить с целевым ПК до включения SDK в установщик.

Официальные источники:
- https://github.com/NVIDIA/Audio2Face-3D
- https://github.com/NVIDIA/Audio2Face-3D-SDK
- https://github.com/NVIDIA/Audio2Face-3D-Training-Framework
- https://huggingface.co/nvidia/Audio2Face-3D-v3.0

### Текущий интеграционный слой

Код и README официального тега Meta MHR v1.0.1 подтверждают 45 identity и 72 face-expression blendshapes; актуальная официальная таблица MHR задаёт FBX mapping: для каждого коэффициента `i` лицевого вектора используется `shape_(45+i)`. В импорте отдельно проверяется точный инвентарь `shape_0..shape_116`. В проект добавлены versioned catalogs:
- `assets/mhr_face_expression_catalog_v1.json` — все 72 коэффициента и соответствующие `shape_45..shape_116`;
- `assets/a2f_arkit_to_mhr_v1.json` — 44 проверенных прямых/симметричных соответствия ARKit → MHR-72.

В PR #292 расширен существующий runtime:
- `MhrNativeShapeKeys` направляет signed MHR coefficients [-1,1] в родные `shape_45..shape_116` через существующий `AvatarFaceAnimationComponent`; отдельного morph writer нет;
- `NvidiaAudio2FaceArkit52` принимает именованные ARKit frames и преобразует 44 подтверждённых канала в 72 MHR коэффициента. Симметричные ARKit каналы распределяются только по соответствующим парным MHR каналам;
- approximate cheekSquint, mouthRoll, mouthShrug и tongueOut не подменяются догадками. TongueOut требует отдельного управления родной цепью костей языка;
- при прекращении потока тайм-аут очищает внешний MHR слой и возвращает управление штатному host MHR-72 потоку;
- опциональный `MetaHumanFaceCurves` режим сохранён для отдельного Epic MetaHuman персонажа, но не считается доказательством совместимости с Meta MHR.

UE 5.6 import validator теперь проверяет не только количество 117 morph targets, но и точные имена `shape_0..shape_116`. Это обязательное условие для native MHR expression mode.

Ограничения: SDK формирует лицевую геометрию, а blendshape weights получают отдельным solver. SDK-to-ARKit output path всё ещё требуется проверить на целевом SDK/plugin build. C++ SDK имеет MIT; UE 5.6 plugin v2.5 заявлен MIT; Audio2Face-3D v3.0 weights распространяются по NVIDIA Open Model License. Для SDK нужны CUDA 12.8+, TensorRT 10.13+, Windows/Linux и Python 3.8–3.10; рекомендуются 4 GB VRAM и 8 GB RAM. Audio2Emotion использует отдельные условия. До успешной нативной UE 5.6 сборки, SDK frame test и визуальной проверки на disposable MHR avatar provider остаётся opt-in и не включается в production.


### Контроль сохранности skin weights при экспорте FBX → GLB

Повторный аудит выявил, что исходный MHR FBX имеет до 7 влияний на вершину, а предыдущий GLB экспорт содержал только `JOINTS_0/WEIGHTS_0`. Проверки суммы весов внутри одного набора не доказывали, что все исходные влияния сохранены.

Исправление в текущей ветке:
- экспорт Blender glTF теперь задаёт `export_all_influences=True` и лимит 8 влияний; этого достаточно для исходного максимума 7;
- `audit_mhr_morph_targets.py` проверяет все пары `JOINTS_n/WEIGHTS_n`, суммирует веса между наборами, проверяет повторные joint indices и требует не менее 7 влияний;
- workflow передаёт `--expected-max-influences 7`;
- новый read-only `audit_mhr_fbx_glb_correspondence.py` сопоставляет экспортированные GLB вершины с исходными FBX вершинами после вычисления преобразования координат, затем сравнивает influence maps по именам костей. Отчёт фиксирует unmatched vertices, split duplicates, разницу весов и bone-name mismatches.

До завершения этого аудита прежний GLB не считается подтверждённо эквивалентным исходному FBX. Экспорт и проверки не переносят и не редактируют веса исходного FBX; новая версия GLB будет принята только при PASS по всем наборам влияний и vertex correspondence.


### Лицензия Meta MHR

Проверена лицензия именно модельных файлов, а не только исходного кода: сопровождающий Meta MHR подтвердил в issue #62, что assets v1.0.1 распространяются под Apache License 2.0, и добавил LICENSE внутрь `assets.zip`. Поэтому workflow теперь требует этот файл и вкладывает копию `MHR_ASSETS_LICENSE.txt` в отчёт, view-pack и GLB artifact. При распространении модели и производных файлов копию лицензии необходимо сохранять.
