# MHR-126 — рабочая сцена ручной калибровки мышечных ориентиров

## Назначение

Скрипт `tools/build_mhr_muscle_surface_calibration_workspace.py` создаёт отдельную Blender-сцену на основе официального MHR LOD0 FBX и текущей очереди из 26 coarse segment bindings.

Для каждой записи создаются два скрытых Empty-ориентира: `origin` и `insertion`. Всего 52 пустых ориентира. Они изначально находятся в нуле сцены, скрыты и имеют статус `UNPLACED`. Нулевая позиция не является анатомической точкой.

## Запуск

```bash
blender --background --python-exit-code 1 \
  --python tools/build_mhr_muscle_surface_calibration_workspace.py -- \
  --fbx <official-MHR-assets>/lod0.fbx \
  --queue assets/mhr_126_surface_calibration_queue.json \
  --out <output-directory>
```

Выход:
- `mhr_126_muscle_surface_calibration_workspace.blend`;
- `mhr_126_muscle_surface_calibration_template.json`;
- `mhr_126_muscle_surface_calibration_report.json`.

## Правила ручной калибровки

1. Сначала восстановить точные мышечные определения и laterality из исходного архива; текущие 26 записей не заменяют 134 мышечных и 126 сухожильных определений из ранее проверенного архива.
2. Проверить анатомическое начало и прикрепление по исходному источнику. Если источник не подтверждает точку, оставить её нерешённой.
3. Размещать ориентиры только на native MHR LOD0 в отдельной рабочей копии. Не использовать названия костей как замену анатомическим точкам.
4. Записать triangle index, barycentric coordinates, mesh-local/world coordinates, surface normal, projection distance, источник, уверенность и reviewer.
5. Не считать coarse `segment_bones` точками энтезиса или готовыми surface masks.
6. Любое дальнейшее построение геометрии и масок выполнять на disposable duplicate.

## Защита исходного рига

Перед и после создания сцены скрипт хеширует:
- 126 костей, их родителей и bind matrices;
- координаты вершин и полигоны LOD0;
- имена vertex groups и все исходные Skin Weights;
- матрицы меша и ссылки Armature Modifier.

Если snapshot отличается, скрипт аварийно завершает работу. В этой стадии не создаются мышечная/сухожильная геометрия, skin weights или runtime deformation.

## Проверки

Python contract tests проверяют схему очереди, уникальность 26 ID, разрешение всех coarse bone references по каноническому каталогу MHR-126, синтаксис Blender-скрипта и fail-closed safety contracts. Полный Blender 5.3.0 импорт и snapshot-проверка выполняются в GitHub Actions. Unreal Engine 5.6 Editor/runtime остаётся отдельным gate и по текущему правилу пропускается.
