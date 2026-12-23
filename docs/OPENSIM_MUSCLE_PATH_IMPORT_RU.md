# Импорт мышечных траекторий OpenSim в AutoMindAI

## Назначение

`tools/import_opensim_muscle_paths.py` извлекает мышечно-сухожильные компоненты, типы точек пути, исходные parent frames, координаты, динамические свойства MovingPathPoint/ConditionalPathPoint и ссылки на PathWrap. Координаты не преобразуются, автоматической привязки к MHR нет.

## Проверка на официальной модели

`tools/validate_opensim_gait2354.py` загружает официальный `gait2354_simbody.osim` из opensim-org/opensim-models и проверяет:
- 54 уникальных мышечных компонента;
- 150 PathPoint, 12 ConditionalPathPoint, 4 MovingPathPoint;
- единицы длины meters;
- отсутствие преобразования координат и включения runtime deformation.

GitHub Actions `OpenSim Gait2354 Reference Audit` запускает unit tests, py_compile и эту проверку на реальном файле. Отчёт сохраняется как artifact.

## Ограничения

- MovingPathPoint и ConditionalPathPoint сохраняют скалярные свойства и socket-ссылки, но не вычисляются.
- PathWrap refs сохраняются, но геометрия обёртывания не вычисляется.
- Выход имеет статус `REFERENCE_PATH_INVENTORY_ONLY`; он не принимается M9/M10 и не включает runtime deformation.
- Для переноса на MHR нужны отдельная регистрация систем координат, анатомическая проверка каждой структуры и surface projection на disposable LOD0 duplicate.
- Gait2354 — модель преимущественно нижних конечностей и туловища, не полный каталог мышц человека.

## Источники и лицензии

- Официальная модель: https://github.com/opensim-org/opensim-models/tree/master/Models/Gait2354_Simbody
- Документация Gait2392/Gait2354: https://opensimconfluence.atlassian.net/wiki/spaces/OpenSim/pages/53086215/Gait+2392+and+2354+Models
- В credits модели указана Creative Commons Attribution 3.0; сохранять авторство и публикации при использовании данных. Перед включением в релиз повторно проверять credits конкретного исходного файла.

## Безопасность

Импортёр не меняет MHR-126, Bind Pose, mesh или исходные Skin Weights. Он не создаёт attachment coordinates для MHR. Ошибка размерности, NaN/Inf, отсутствие поддерживаемых muscle path components или повторяющиеся имена приводят к отказу импорта.


## Проверка Gait2392

`tools/validate_opensim_gait2392.py` загружает обе официальные parameterization модели Gait2392:
- `gait2392_millard2012muscle.osim` — Millard2012EquilibriumMuscle;
- `gait2392_thelen2003muscle.osim` — Thelen2003Muscle.

Для каждой версии проверяется 92 уникальных muscle components и структура GeometryPath: 288 PathPoint, 26 ConditionalPathPoint, 8 MovingPathPoint. Варианты сохраняются раздельно: это разные модели параметров мышечной механики, а не 184 независимые мышцы.

GitHub Actions `OpenSim Gait2392 Reference Audit` выполняет компиляцию Python-файлов, unit tests и скачивание/проверку обеих официальных моделей. JSON inventory публикуется как CI artifact.

Результат остаётся `REFERENCE_PATH_INVENTORY_ONLY`. Он не включает OpenSim dynamic evaluation, PathWrap solver, преобразование координат, MHR mapping или runtime deformation.


## Единый реестр Gait2354 + Gait2392

`tools/validate_opensim_muscle_registry.py` загружает три официальных файла: Gait2354, Gait2392 Millard2012 и Gait2392 Thelen2003. Реестр строится по точному имени OpenSim muscle component. Повторные записи одного имени схлопываются в одну запись с сохранением раздельных исходных моделей и механических вариантов.

Проверка требует совпадения наборов имён Gait2392 Millard2012 и Thelen2003. Межмодельное пересечение Gait2354/Gait2392 вычисляется из фактических имён файлов, а не задаётся вручную. Список имён, встречающихся только в одной модели, сохраняется в JSON.

Анатомические псевдонимы, группы мышц и MHR bone mapping намеренно остаются незаполненными: совпадение имён OpenSim не является доказательством анатомической эквивалентности или attachment location. Точки остаются в исходных OpenSim parent frames и метрах. Реестр — reference-only, не включает dynamic evaluation, coordinate conversion или runtime deformation.

GitHub Actions `OpenSim Cross-Model Muscle Registry` повторно скачивает официальные источники, запускает unit tests импортёра и публикует JSON artifact с SHA-256 каждого файла.


## Очередь анатомической проверки OpenSim → MHR-126

Инструмент `tools/build_opensim_mhr_anatomy_review_queue.py` сопоставляет единый OpenSim registry с существующими каталогами `muscle_attachment_registry_v1.json`, `mhr_126_muscle_bindings.json` и каноническим `mhr_126_bone_catalog_ru.json`.

Инструмент:
- проверяет наличие ровно 126 уникальных канонических MHR bone names;
- проверяет, что все кости существующих coarse segment proxies присутствуют в каноническом каталоге;
- извлекает сторону только из явного суффикса имени `_l/_r/_left/_right`;
- выполняет только точное лексическое сравнение имён после нормализации разделителей;
- формирует индивидуальную очередь ручной проверки для каждой мышцы.

Совпадение имени не назначает анатомическую группу, origin, insertion или MHR joint. Все такие поля остаются пустыми до проверки по источнику и поверхности. Coarse proxies не повышаются до анатомических привязок. Не выполняются coordinate conversion, surface projection, генерация геометрии или runtime deformation. MHR skeleton, bind pose, mesh и native Skin Weights неизменны.

CI публикует JSON review queue как artifact. Этот этап — подготовка проверяемой очереди, а не утверждение о завершённой анатомической классификации.
