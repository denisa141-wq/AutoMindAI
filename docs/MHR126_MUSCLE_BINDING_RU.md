# MHR-126: каталог костей и привязка мышц

## Канонический скелет
Источник — Meta MHR v1.0.1 LOD0. Каталог `assets/mhr_126_bone_catalog_ru.json`
содержит 126 канонических имён без переименования исходных костей.
Каждая кость имеет английскую подпись `name_en` и русскую справочную подпись `name_ru`.
Для интерфейса по умолчанию использовать `name_en`; подписи не являются runtime-идентификаторами.

## Мышечные привязки
`assets/mhr_126_muscle_bindings.json` содержит 26 семантических записей:
12 парных мышечных групп и 2 срединные части прямой мышцы живота.
Привязки указывают на существующие сегменты MHR как на кандидаты для начала
и прикрепления. Это не готовые координаты энтезисов: для production необходимо
уточнить поверхностные ориентиры на исходной геометрии и проверить их в Blender.

## Защита от ошибочных костей
`MuscleSystem` теперь требует загрузить набор костей скелета через
`set_skeleton_bones()`. Добавление мышцы блокируется, если любая точка
прикрепления ссылается на отсутствующую кость. Повторяющиеся и пустые имена
в наборе скелета отклоняются.

## Ограничения / незакрытые проверки
- Skin weights старых 66-костных объектов не переносились.
- Не изменялись bind pose, исходные FBX/GLB и веса MHR.
- Координаты мышечных прикреплений, сухожилий и связок требуют Blender-калибровки.
- Нужны Blender deformation tests на disposable copy и проверка импорта в UE5.6.
- Нельзя считать эту работу завершённой анатомической деформацией до прохождения этих проверок.


## MHR bone display labels

The primary MHR-126 export uses the canonical source bone identifiers (for example, `c_spine3`, `l_uparm`, and `l_talocrural`) unchanged. The complete 126-entry catalog supplies English UI labels through `name_en` and Russian secondary descriptions through `name_ru`. The Blender export pipeline embeds these values into each corresponding glTF joint node under `extras.automindai_bone_label`. This is display metadata only: it does not rename bones or alter hierarchy, bind pose, mesh geometry, or skin weights. The exporter fails closed if the catalog and exported 126 joints do not match exactly.
