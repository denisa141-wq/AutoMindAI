# AutoMindAI — Bevy MHR preview

Отдельный Rust-проект предпросмотра существующего Meta MHR-аватара на Bevy 0.20.1. Проект не заменяет Android Filament renderer и не меняет исходные FBX/GLB.

## Запуск

Из каталога tools/bevy-mhr-preview:

    cargo fmt --all -- --check
    cargo test --all-targets
    cargo run --release
    cargo run --release -- --lod3

Без параметров загружается мобильный mhr_mobile_lod6.glb; --lod3 переключает на более детальный mhr_mobile_lod3.glb.

Управление: удерживать SPACE — тестовое открытие челюсти; LEFT / RIGHT — поворот персонажа.

## Источники модели

Превью использует канонические Android-ресурсы напрямую:

- android/app/src/main/assets/avatar/mhr_mobile_lod6.glb
- android/app/src/main/assets/avatar/mhr_mobile_lod3.glb

Вторые копии файлов не создаются.

## Адаптер мимики

src/mhr_expression.rs экспортирует ресурс MhrExpressionCoefficients с 72 значениями MHR и функцию write_mhr_coefficients. По существующему каталогу assets/mhr_face_expression_catalog_v1.json коэффициент i записывается в morph target shape_(45+i). Значения ограничиваются диапазоном [-1, 1]; NaN/Inf заменяются нулём; отсутствующие target indices пропускаются безопасно.

В тестовом просмотрщике SPACE меняет только coefficient 24 (jawDrop -> shape_69). Это тестовый ввод, не аудио lip-sync.

## Ограничения

- В мобильных GLB есть один основной меш тела, 126 суставов, 117 morph targets и PBR-материал без текстурных изображений.
- Отдельные меши глаз, зубов, языка и волос в этих мобильных экспортных файлах отсутствуют.
- В GLB пока нет готовых skeletal/facial animation clips.
- На сервере отсутствует GPU/display; можно собрать и тестировать код, но нельзя подтвердить живой Bevy-кадр.
- Это desktop preview harness. Android UI пока продолжает использовать Filament, пока отдельная GameActivity/native integration не проверена.

Диагностические CPU-рендеры Blender сохранены в docs/MHR_BEVY_MOBILE_LOD3_PREVIEW.png и docs/MHR_BEVY_MOBILE_LOD6_PREVIEW.png. Их временный normal-based материал используется только для визуальной проверки геометрии и позы; GLB-файлы не изменяются.
