# AutoMindAI — повторный аудит имеющихся файлов (2026-12-20)

## Подтверждено
- Официальный архив University of Denver Visible Human Female Final STL найден в Library и материализован в `/mnt/data/automindai_reaudit/Final 3D STL Models-stl (1).zip`.
- Официальный `MetaData.zip` найден и распакован в `/mnt/data/visiblehuman_official_metadata/MetaData/`.
- 128/128 локальных STL из `anatomy_stl_audit/AutoMindAI_Skeleton_Assembly/source_stl` побайтно совпали с официальными STL по SHA-256. Различий и отсутствующих файлов: 0.
- Категории: 28 костей, 76 мышц, 16 хрящей, 8 связок; стороны: 65 Left, 63 Right.
- Metadata содержит шесть таблиц: Left/Right initial volumes, final volumes и overclosure.
- В Right Overclosure 21 значение `1000`; README официального набора объясняет `1000 mm` как sentinel для участков, требовавших ручной коррекции на более ранних сглаженных поверхностях, а не как буквальный зазор финальных STL.

## Состояние AutoMindAI
- Канонический риг: MHR-126; 126 костей. Существующий GLB и Blender-сцены найдены.
- Анатомия STL остаётся отдельной справочной геометрией в исходных координатах: `UNREGISTERED`, `NOT_BOUND_TO_MHR126`.
- Перенос Skin Weights не выполнялся. MHR rig, bind pose, веса и production scene не изменялись.
- Blender 5.3.1 runtime в текущем контейнере отсутствует; локальный Blender import/визуальная проверка не выполнены.
- GitHub PR #346 открыт как Draft, не merged; head `49f520f64f3c8d77ab570943f47eb0d93fc97e88`; 7 workflow runs для этого SHA завершились success.

## Уже выполненные проверки (не повторять без причины)
- Инвентаризация и топология 128 STL, пары сторон и нормализация четырёх вариантов имён на уровне импортера.
- Проверка объёмов против официальных таблиц и построение размерного каталога.
- MHR-126 audit, endpoint/landmark audit и coordinate-registration preflight.
- Skull/TMJ: отдельные прототипы и отчёты геометрии/топологии/clearance/motion; анатомическая калибровка остаётся неутверждённой.
- Создан importer patch с preflight/rollback/idempotency и сохранением UNREGISTERED/NOT_BOUND статуса; Python syntax compile PASS, но Blender runtime не запускался.

## Не завершено / блокеры
1. Landmark-based registration STL ↔ MHR-126 (оси, единицы, translation/rotation ещё не доказаны; прежний fit отклонён).
2. Blender 5.3.1 runtime import на копии production base scene и визуальная проверка.
3. Проверка конкретных парных поверхностей/зазоров только если нужна для нового решения; официальный Final STL уже исправлен авторами, исходные файлы совпадают побайтно.
4. Отдельная полноценная геометрическая база сухожилий: текущий VHF набор содержит мышцы/кости/хрящи/связки, но не отдельный каталог сухожилий.
5. В репозитории PR #346 остаётся Draft; merge не выполнялся.

## Инварианты
Не менять MHR-126, skin weights, bind pose, production scene или исходные STL до подтверждённой регистрации и прохождения Blender 5.3.1 QA.
