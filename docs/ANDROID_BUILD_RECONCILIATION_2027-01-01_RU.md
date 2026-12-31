# AutoMindAI — итоговая интеграция и проверка сборок

Дата проверки: 1 января 2027 года.
Интеграционная ветка: `integration/final-reconcile-20270101`.
Исходная локальная `main`: `dd5eb1d2be66b46693d65dd00df60ec841da8c38`.
Резервная ветка до интеграции: `safety/main-pre-merge-20261231`.
Проверенный кодовый коммит: `cecc4753b91e717c6814e7ba03e21b32b5d0c083`.
До завершения финального fast-forward изменения в `main` не вносились.

## Что объединено

- Android 0.4.0: исправлены отложенная регистрация Gradle-задач, обработка APK build tickets, Qwen download status UI, удаление заметок, thermal API guard, Android resource qualifiers и SAF persistable permissions. Артефакты проверяются по исходной ревизии и SHA-256.
- Локальный Android 2D portrait: Classic portrait, анимация рта во время речи, Tech GIF, переключение стиля и связь с состояниями listening/thinking/speaking/error. Существующий WSS/UE5 relay для 3D-состояний сохранён.
- Desktop Qt/QML avatar: bridge экспортирует pupil dilation и gaze yaw/pitch; основной и компактный 3D-виджеты получают eye, face и tongue channels. Исправлен знак вертикального gaze.
- UE5 companion test avatar: добавлен `UMhrExpressionRuntimeComponent`, подключённый к существующему `AvatarFaceAnimationComponent`, с входом `CompanionMhr72` и режимом `MhrNativeShapeKeys`. Старые avatar-state/speech subscriptions сохранены. Face mesh остаётся назначаемым в Blueprint.
- UE5 MHR safety: expression input и tick теперь отклоняют пустой `USkeletalMeshComponent` без назначенного SkeletalMesh asset; validation учитывает реальный asset, а не только pointer компонента.
- Stage46 durable sync: защита путей очереди от symlink-ancestor traversal; retry/reconciliation контракты сохранены.
- DevAgent: повторный Enqueue с одинаковыми ID/payload/priority идемпотентен; конфликтующие данные отклоняются.
- Обновлены регрессионные контракты и `FILE_MANIFEST.txt` (2629 путей).
- MHR assets: все 7 исходных FBX LOD0–LOD6 присутствуют как обычные Git binary blobs (mode 100644), не LFS pointers; фактические размеры и SHA-256 сверены с `MHR_FBX_SHA256_MANIFEST.json` — 47,679,104 bytes суммарно. Статус хранения в JSON-манифесте и исторических отчётах исправлен. Дополнительно выполнен воспроизводимый Blender 3.0.1 import inventory: 1 mesh, 126-bone armature, 73,639 vertices, 147,274 polygons, 235 shape-key blocks и 117 пар `.001` с нулевой разницей координат; это version-specific finding, требует сравнения с Blender 5.3/UE5 и не доказывает дефект исходного FBX.
- MHR preview pipeline: из FBX создан локальный GLB (219,778,832 bytes, build output ignored by Git); включён экспорт всех skin influences. Независимый FBX↔GLB audit — PASS: 126 bones, max 7 influences, 0 unmatched vertices, 0 weight mismatches, max weight delta 0.0, max position error 7.43e-7. JSON отчёт хранится в `docs/audits/MHR_LOD0_GLB_CORRESPONDENCE_2027-01-01.json`. GLB не считается production avatar до визуальной проверки в Qt/UE.

## Причины исправленных дефектов Android и Stage46

1. Gradle Kotlin DSL обращался к `assembleDebug` до регистрации Android variant tasks; регистрацию перевели на ленивую конфигурацию задач.
2. `MainActivity.kt` использовал `QwenDownloadPresentation` без импорта из `com.automindai.ai`; импорт восстановлен.
3. AGP `assembleDebug`, `assembleRelease` и `bundleRelease` являются агрегирующими задачами без собственных outputs. Проверку и публикацию артефактов привязали к реальным `packageDebug`, `packageRelease` и `packageReleaseBundle`.
4. Вызов `PowerManager.removeThermalStatusListener` защищён проверкой API 29 при `minSdk=26`.
5. `android:windowLightNavigationBar` вынесен в `values-v27/styles.xml`, поскольку атрибут требует API 27.
6. `PhoneStorageActivity` проверяет persistable grant и допустимые READ/WRITE flags до вызова `takePersistableUriPermission`.
7. Stage46: `DurableSyncQueue` проверяет symlink в предках пути, предотвращая перенаправление временного файла; DevAgent RuntimeControl отклоняет повторный goal ID с конфликтующими данными и не выполняет одинаковую задачу повторно.
8. Android portrait использует локальные ресурсы и ограниченное время кадров; существующий WSS/UE5 relay для 3D-состояний не заменён.

## Результаты проверок

- CMake Release/Ninja с Qt 6: полная сборка — 373/373 build steps; собраны automindai_gui, Qt Quick3D bridge, DevAgent control client и Qt test targets.
- CTest после окончательных изменений: 141/141 PASS, 0 failures.
- Python: 839 passed, 2 warnings, 116 subtests passed. Предупреждения: установленная связка Starlette/httpx deprecated и тест намеренно создаёт ZIP с повторяющейся записью.
- Android Gradle `:app:verifyAndPublishDebugApkArtifact`: BUILD SUCCESSFUL.
- Android `:app:testDebugUnitTest`: 144 tests, 0 failures, 0 errors, 0 skipped.
- Android lint: 0 errors, 95 warnings. Среди предупреждений — локализация текстов (`SetTextI18n`) и устаревшие Android API; сборку они не блокируют.
- Android APK packaging: `arm64-v8a` и `x86_64`; `tools/qa/check_apk.py` прошёл.
- Android APK signature: `apksigner verify` — PASS, v2 debug signature.
- `python3 tools/update_file_manifest.py --check`: PASS; `git diff --check`: PASS. Новый `tools/audit_mhr_fbx_visual_data.py` повторно исполнен в Blender background mode; JSON inventory сохранён в `docs/audits/` и покрыт контрактными тестами.

## Android Debug APK 0.4.0

- Package: `com.automindai`.
- `versionName=0.4.0`, `versionCode=4`, `minSdk=26`, `targetSdk=36`.
- DEX: 8; ABI: `arm64-v8a`, `x86_64`.
- Размер: 12,876,318 bytes.
- SHA-256: `4ecef83c743eb3a2c3fd35feb26a02e39deb63c734f00ce5b5b3b9a6c16c5627`.
- Файл: `android/app/build/outputs/apk/debug/app-debug.apk`.
- Реестр артефактов: `/tmp/automindai-final-registry-20270101/registry.json`; итоговый Gradle verify/publish обновляет `source_revision`, `validation` и `current` по финальному коммиту.

## Что не удалось проверить в этой серверной среде

- Desktop GUI и Qt Quick3D собраны; chat_controller_qt_test и avatar_presentation_bridge_qt_test вошли в CTest и прошли. Само GUI-приложение не запускалось в интерактивной графической сессии, поэтому визуальный рендер модели/лица/языка на экране не подтверждён.
- UE5 Editor/toolchain в среде отсутствует. MHR runtime component подключён и проверен статическим контрактом; реальная UBT/UHT-сборка, Blueprint assignment проверенного face mesh и визуальный runtime не проверялись.
- Debug APK не устанавливался и не запускался на физическом Android устройстве; instrumentation tests не выполнялись.
- Локальный Qwen3 inference, реальное потребление RAM/температура/latency и длительный soak не измерялись на телефоне.
- Release APK/AAB, production signing и Play Store publication не выполнялись. Текущий APK подписан debug-ключом и предназначен для тестирования.

Эта проверка подтверждает серверную сборку доступных targets и прохождение перечисленных тестов, но не объявляет Android 0.4.0 production-ready. Перед релизом нужны проверка на физическом устройстве, Qt/UE5 сборки в соответствующих SDK-средах и production signing.

## Повторная проверка объединённой main на новом сервере

Проверка выполнена после слияния candidate и Stage46 в локальную `main` (2026-12-31):

- CMake Release/Ninja: configure успешен, сборка — 337/337 шагов.
- CTest: 131/131 PASS, 0 failures; включая `durable_sync_queue_tests`, `automindai_runtime_control_tests` и остальные тесты DevAgent.
- Qt GUI/Quick3D target на новом сервере не собран: CMake не обнаружил Qt 6.2+ с Qt Network и штатно отключил desktop GUI target. Это ограничение окружения, а не успешная проверка Qt runtime.
- Python pytest-проверки на новом сервере не запускались: модуль `pytest` и исполняемый файл pytest в доступном окружении отсутствуют.
- `python3 tools/update_file_manifest.py --check`: PASS; `git diff --check`: PASS.
