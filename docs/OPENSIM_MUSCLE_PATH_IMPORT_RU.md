# Импорт мышечных траекторий OpenSim в AutoMindAI

## Назначение

`tools/import_opensim_muscle_paths.py` извлекает из OpenSim XML перечень мышечно-сухожильных компонентов, типы точек пути, их исходные parent frames, исходные координаты и ссылки на PathWrap. Это слой источников и инвентаризации, а не физическая привязка к MHR.

Пример источника: OpenSim Gait2354/Gait2392. Официальное описание Gait2392 указывает 92 musculotendon actuators, представляющих 76 мышц; Gait2354 — упрощённый вариант с 54 actuators. Это модели преимущественно нижних конечностей и туловища, не полный анатомический каталог всего тела.

## Запуск

```bash
python tools/import_opensim_muscle_paths.py --model gait2354_simbody.osim --out build/opensim_muscle_paths.json
python -m unittest tests.test_opensim_muscle_path_import -v
```

## Границы интеграции

- Координаты остаются в исходных OpenSim parent frames и единицах.
- Никакого автоматического сопоставления OpenSim body names с MHR bone names нет.
- MovingPathPoint и ConditionalPathPoint экспортируются как типизированные точки; их кинематика требует вычисления в OpenSim.
- PathWrap ссылки сохраняются, но их динамическая геометрия не пересчитывается этим импортёром.
- Выходной JSON помечен `REFERENCE_PATH_INVENTORY_ONLY`; он не принимается M9/M10 и не включает runtime deformation.
- Для переноса на MHR требуется отдельная регистрация систем координат, анатомическая проверка каждой структуры и surface projection на disposable LOD0 duplicate.

## Источники и лицензии

- OpenSim Gait2392/Gait2354 documentation: https://opensimconfluence.atlassian.net/wiki/spaces/OpenSim/pages/53086215/Gait+2392+and+2354+Models
- Official model repository: https://github.com/opensim-org/opensim-models
- Условия распространения проверять по credits/license внутри конкретного .osim и репозитория. Наличие модели в OpenSim не означает автоматического разрешения включать её данные в коммерческий пакет без атрибуции.

## Безопасность

Импортёр не меняет MHR-126, Bind Pose, mesh или Skin Weights. Он не создаёт attachment coordinates для MHR. Ошибка размерности, NaN/Inf, отсутствие поддерживаемых muscle path components или повторяющиеся имена приводят к отказу импорта.
