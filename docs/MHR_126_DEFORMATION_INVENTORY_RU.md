# Полная карта деформации MHR-126

Скрипт `tools/audit_mhr_126_deformation_inventory.py` выполняет read-only инвентаризацию всех 126 костей официального Meta MHR v1.0.1 LOD0 в Blender 5.3.

Для каждой кости отдельно записываются родитель, `use_connect`, `use_deform`, наличие одноимённой vertex group, число вершин с положительным весом, coverage, сумма/среднее/минимум/максимум весов и механическая категория.

Категории не являются анатомическими выводами:
- `DEFORM_INFLUENCES_MESH`: deform-флаг включён и есть фактическое влияние.
- `DEFORM_FLAG_NO_INFLUENCE`: deform-флаг включён, но положительных весов нет.
- `NON_DEFORM_WITH_GROUP_INFLUENCE`: deform-флаг выключен, но группа имеет веса.
- `NON_DEFORM_NO_INFLUENCE`: выключен deform и нет влияния.

Также проверяются уникальность 126 имён, число вершин без положительного влияния, отрицательные/нечисловые веса, диапазон числа влияний и суммы весов на вершину. Скрипт не изменяет кости, bind pose, mesh или Skin Weights. Отсутствие влияния само по себе не объявляется ошибкой: назначение кости требует отдельной проверки по иерархии и спецификации рига.

Запуск:
```bash
blender --background --python-exit-code 1 --python tools/audit_mhr_126_deformation_inventory.py -- --fbx /path/to/lod0.fbx --out /path/to/mhr_126_deformation_inventory.json
```

UE5.6 Editor/runtime и физическое устройство не проверяются этим аудитом.
