# Полная карта деформации MHR-126

Инструмент `tools/audit_mhr_126_deformation_inventory.py` выполняет read-only инвентаризацию официального Meta MHR v1.0.1 LOD0 в Blender 5.3.

Для каждой из 126 костей отдельно фиксируются родитель, `use_connect`, `use_deform`, наличие одноимённой vertex group, фактическое число вершин с положительным весом, coverage и распределение весов.

Механические категории не определяют анатомическую роль:
- `DEFORM_INFLUENCES_MESH`: deform-флаг включён и есть фактическое влияние.
- `DEFORM_FLAG_NO_INFLUENCE`: deform-флаг включён, но положительных весов нет.
- `NON_DEFORM_WITH_GROUP_INFLUENCE`: deform-флаг выключен, но группа имеет веса.
- `NON_DEFORM_NO_INFLUENCE`: выключен deform и нет влияния.

Отчёт также содержит unmatched vertex groups, вершины без положительного влияния, отрицательные/нечисловые веса, диапазон числа влияний и суммы весов на вершину. Отсутствие влияния само по себе не считается доказанной ошибкой: роль кости требует отдельной проверки.

Скрипт не изменяет и не сохраняет FBX, кости, bind pose, mesh или Skin Weights. Он запускается в отдельном процессе Blender на импортированной копии исходного файла.

```bash
blender --background --python-exit-code 1 --python tools/audit_mhr_126_deformation_inventory.py -- --fbx /path/to/lod0.fbx --out /path/to/mhr_126_deformation_inventory.json
```

UE5.6 Editor/runtime и физическое устройство этим аудитом не проверяются.
