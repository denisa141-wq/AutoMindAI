# Интеграция анатомической модели Écorché в AutoMindAI

Статус: источник закреплён по commit; импортный pipeline добавлен; фактический Blender/Unreal импорт ожидает выполнения GitHub Actions и проверки в UE 5.6.

## Источник и лицензия

- Репозиторий: https://github.com/Charleeh/ecorche
- Зафиксированный commit: 320805e06aee51e2e6f6b22533eb2a59d43f2d4d
- GLB: model/ecorche.glb, 14,314,536 bytes.
- Catalog: model/ecorche.structures.json, 634 именованных записей.
- Модель и производные mesh: CC BY-SA 4.0. Любые распространяемые производные геометрии должны сохранять CC BY-SA 4.0.
- Обязательная атрибуция: Écorché (github.com/Charleeh/ecorche), CC BY-SA 4.0. Based on BodyParts3D, © The Database Center for Life Science, CC BY 4.0, and Z-Anatomy by Gauthier Kervyn, CC BY-SA 4.0.

## Фактический состав каталога

- 198 bone meshes.
- 42 cartilage meshes.
- 159 deep muscle meshes.
- 203 superficial muscle meshes.
- 28 teeth и 4 eye meshes.
- Всего 634 записи.

Важно: каталог содержит 634 именованных структурных mesh, а не 634 кости рига. Это не armature и не скелет для анимации.

## Что модель НЕ содержит

- Отдельного полного набора сухожилий. Переходы к сухожилиям/апоневрозам обозначены цветом вершин на некоторых мышечных поверхностях; отдельный полный tendon inventory отсутствует.
- Связок и суставных капсул.
- Органов, сосудов, нервов и кожи.
- Женского варианта, рига и поз.

Следовательно, Écorché закрывает существенную часть reference-геометрии костей, хрящей и мышц, но не закрывает весь запрос на полную анатомию. Для связок, суставных структур и самостоятельных сухожилий потребуется отдельный источник, например отдельные лицензированно проверенные части Z-Anatomy и Visible Human lower-extremity dataset. Их нельзя смешивать без provenance и проверки координат.

## Интеграционный pipeline

Workflow: .github/workflows/ecorche-anatomy-reference.yml.

1. Загружает GLB, каталог и лицензионные notices с закреплённого upstream commit.
2. Проверяет размер GLB и Git blob SHA-1, чтобы обнаружить подмену источника.
3. Blender 4.2.23 проверяет GLB v2 и каталог, импортирует геометрию и экспортирует FBX.
4. Загружает GitHub Actions artifact automindai-ecorche-anatomy-reference с исходным GLB, FBX для Unreal, каталогом, лицензией, атрибуцией и отчётом.
5. Импорт FBX в UE 5.6 выполняется как Static Meshes, без Skeletal Mesh, Armature, Animation и автоматического объединения объектов.

## Путь в Unreal

Целевой каталог: Unreal/AutoMindAICompanion/Content/Anatomy/References/Ecorche.

Содержимое держать в отдельном reference level/collection. Сохранять отдельные объекты и имена. Не включать в production avatar автоматически.

## Защита существующей анатомии AutoMindAI

- MHR остаётся ровно 126 костей.
- Не заменять MHR 126 на 198 анатомических mesh-объектов.
- Не выполнять автоматический skin-weight transfer.
- Не менять bind pose, hierarchy, transforms или исходный MHR FBX.
- Не менять AvatarFaceAnimationComponent, FaceCurveDriverComponent, MHR DNA/RigLogic и expression coefficients.
- Не включать runtime deformation до отдельного mapping и deformation test.

## Критерии приёмки

- Workflow завершился успешно.
- GLB SHA и размер совпадают с закреплённым upstream.
- Каталог содержит все 634 записи с ожидаемыми количествами.
- Blender импортировал не менее 634 mesh объектов и экспортировал FBX.
- В UE 5.6 проверены масштаб, оси, материалы, vertex colours, раздельность объектов и производительность.
- MHR-126 и существующие лицевые/мышечные компоненты не изменены.

До прохождения последнего UE 5.6 gate интеграция считается reference-stage, а не завершённой production-анатомией.

## Медицинское ограничение

Источник предназначен для обучения, визуализации и дизайна, не для диагностики или лечения. Геометрия упрощена и не является медицинским устройством.
