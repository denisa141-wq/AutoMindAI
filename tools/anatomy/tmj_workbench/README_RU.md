# AutoMindAI — единая система аудита ВНЧС

Единая точка входа для неразрушающей проверки исходной пары «череп + нижняя челюсть» и построения карты областей-кандидатов. Геометрические факты отделяются от анатомических выводов.

## Запуск

\`\`\`bash
python -m pip install -r tools/anatomy/tmj_workbench/requirements.txt
\`\`\`

Поместить локальные исходники (не добавлять их в Git) в:
- \`tools/anatomy/tmj_workbench/inputs/AutoMindAI_user_skull_pair_unregistered.glb\`
- \`tools/anatomy/tmj_workbench/inputs/SKULL_MANDIBLE.stl\`

Запустить из корня репозитория:
\`\`\`bash
python tools/anatomy/tmj_workbench/run_tmj_workbench.py
\`\`\`

Альтернативные пути:
\`\`\`bash
python tools/anatomy/tmj_workbench/run_tmj_workbench.py --pair-glb /path/skull_pair.glb --jaw-stl /path/mandible.stl --output-dir tools/anatomy/tmj_workbench/output
\`\`\`

## Выходные материалы
- \`AutoMindAI_TMJ_coordinate_frame_audit.json\` — геометрия, трансформации, SHA-256 и сравнение массива вершин/граней челюсти GLB ↔ STL.
- \`AutoMindAI_TMJ_landmark_candidate_inspection.json\` — координатные ROI; это не подтверждённые анатомические ориентиры.
- \`AutoMindAI_TMJ_landmark_candidate_inspection.png\` — проекции X–Z и Y–Z для навигации.
- \`AutoMindAI_TMJ_workbench_status.json\` — единый машинно-читаемый статус и блокирующие проверки.

## Защита геометрии
- Исходные STL/GLB остаются локальными и не входят в репозиторий.
- Скрипт только читает исходную геометрию: нет регистрации, трансформации, масштабирования, ремонта, ремешинга или сварки.
- MHR-126, c_head, c_jaw и Skin Weights не изменяются.
- Неизвестные единицы, оси, handedness и анатомическая сторона не угадываются.
- Успешный аудит не означает анатомическую посадку, клинический суставной зазор или готовую биомеханику.

## Ограничения
Система не назначает истинные condylion, суставную ямку, суставное возвышение или ось движения. Нужны единицы, ориентация сканирования и независимый просмотр аксиальных, сагиттально-косых и коронально-косых срезов. Нейтральная окклюзия и физиологические траектории диска остаются заблокированными до этой проверки.

Blender runtime и UE 5.6 Editor/runtime не заявляются как пройденные этим CLI.
