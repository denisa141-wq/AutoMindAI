# AutoMindAI 0.4.0 — Stage43: интеграция и усиление проверок

**Статус:** интеграционный кандидат Stage43. Локальная C++/Python проверка прошла; Android, Qt GUI и Unreal runtime не подтверждены из-за отсутствующих SDK/движков и сетевой недоступности Gradle distribution.

## Базовая точка и сохранность

Stage43 создан поверх локальной ветки `integration/automindai-0.4.0-stage42`, исходный HEAD Stage42: `81bf91c3b8b5294e4c14a6076554ee235791b969`. Перед изменениями создана резервная копия исходного дерева и затрагиваемых файлов в `/mnt/data/automindai-stage43-backup-20261231`. ZIP Stage42 проверен по SHA-256 и CRC. Сам ZIP не содержит `.git` и истории/веток других агентов; поэтому эта ветка является проверенной интеграцией переданного снимка, а не доказательством слияния всех внешних агентских веток.

GitHub и Desktop Commander не использовались. Существующие резервные каталоги, релизы и не затронутые компоненты не удалялись.

## Изменения Stage43

1. **Тестовая инфраструктура Python.** Добавлен `pytest.ini` с областью поиска поддерживаемых тестов первого уровня. Исторические резервные копии и vendored-проекты со своими зависимостями больше не собираются как единый тестовый пакет. Для Blender-тестов требуется запуск из Blender Python с `bpy`; сервисы memory/speech проверяются отдельно в своих каталогах. Добавлен `docs/TESTING.md`, ссылка добавлена в README.
2. **Gradle wrapper.** Для Gradle 9.9.4 закреплён SHA-256 distribution ZIP. Исполняемый бит `android/gradlew` восстановлен в `0755`; контрольный тест проверяет wrapper JAR и distribution checksum.
3. **Реестр артефактов.** Закрытые build tickets (`failed`, `cancelled`, `published`, `superseded`) теперь неизменяемы. Поздняя регистрация после `failed`/`cancelled` не может продвинуть артефакт в `current`. Добавлены три регрессионных теста и уточнена документация.
4. **Unreal viseme contract.** Устаревшее статическое ожидание поэлементного `QueuedVisemes.Add(...)` заменено проверкой фактической пакетной реализации: подготовка `ParsedBatch`, атомарное добавление через `QueuedVisemes.Append(...)` и общий предел 512 событий. Реализация компонента не менялась.
5. **Аватар 2D/3D.** Компактная панель агента теперь учитывает `avatarController.avatarMode` перед загрузкой сцены `Avatar3D.qml`, как уже делал основной экран. Это не позволяет обходить аппаратный resource governor и создавать лишнюю 3D-нагрузку при выбранном runtime-режиме 2D. Добавлена регрессионная проверка.
6. **Манифест и документация.** `FILE_MANIFEST.txt` синхронизирован с индексом Git. Пропущенные в смонтированном дереве базовые документы восстановлены из проверенного Stage42 ZIP.

## Проверки

- `python -m pytest -q` — **820 passed**, 116 subtests passed; одно ожидаемое предупреждение `zipfile` создаётся тестом дублирующихся ZIP-записей.
- `python -m pytest -q tools/tests/test_artifact_registry.py` — **26 passed**.
- `python -m pytest -q` в `server/memory_gateway` — **34 passed**.
- `python -m pytest -q` в `server/speech_gateway` — **9 passed**.
- Training Engine (`training_engine/tests` и `tests/test_synthetic_trajectory_factory.py`) — **61 passed**, 5 subtests passed.
- `ctest --test-dir /tmp/automindai-stage43-build --output-on-failure --parallel 2` — **105/105 passed**.
- CMake Release configure с Ninja и `BUILD_TESTING=ON`, Qt discovery отключён явно — PASS.
- Полная доступная CMake сборка — PASS; CLI `automindai --version` — `0.28.0`.
- `python -m py_compile` для изменённых Python-модулей — PASS.
- `tools/update_file_manifest.py --check` — PASS.
- `git diff --check` — PASS.

## Неподтверждённые проверки и блокеры

1. **Android:** JDK 21 доступен. `./gradlew --version` не смог загрузить Gradle 9.9.4 из-за DNS/network ошибки `UnknownHostException` для `services.gradle.org`. Android SDK, `adb` и `sdkmanager` в среде отсутствуют. APK/AAB, Android Lint и instrumentation/device tests не запускались.
2. **Qt Desktop:** Qt 6.2+ SDK и QML runtime отсутствуют; CMake был сконфигурирован с `CMAKE_DISABLE_FIND_PACKAGE_Qt6=ON`. Поэтому Qt GUI target, Qt-specific tests и реальный QML рендер не подтверждены. CTest 105/105 относится к доступным non-Qt и контрактным проверкам.
3. **Unreal Engine:** Unreal Editor/Build Tool отсутствует. Прошли исходные контрактные тесты, но сборка Unreal модуля и проверка MetaHuman/GLB runtime не выполнялись.
4. **Blender:** модуль `bpy` отсутствует в системном Python; Blender integration нужно проверять из установленного Blender.
5. **Агентские источники:** исходный ZIP не содержал Git remote/веток. В ходе последующей проверки Library найдены отчёты и контрольные суммы отдельной DevAgent unified integration, Stage34 handoff и training/source candidate. Однако raw ZIP/bundle байты этих источников недоступны для чтения/материализации в текущей среде; Dropbox-поиск по тем же именам также не вернул файлов. README DevAgent merge отдельно предупреждает, что его bundle построен на синтетической импортной базе и требует сверки с текущим HEAD. Поэтому эти изменения не накладывались вслепую. Подробная матрица: `docs/INTEGRATION_SOURCE_MATRIX_RU.md`.
6. **Ручная проверка устройства:** физический Android-телефон и аппаратные runtime-профили не подключены. Переключение 2D/3D проверено по исходному контракту; фактическое поведение на устройстве остаётся открытым gate.

## Решение

Stage43 закрывает выявленные дефекты тестовой инфраструктуры, build-ticket lifecycle и согласованности 2D/3D resource gating. Он остаётся **кандидатом**, а не подтверждённым релизом AutoMindAI 0.4.0. Релизный gate открывается только после сборки и проверки Android APK/AAB, Qt GUI и нужных runtime-компонентов в средах с соответствующими SDK/движками, плюс сверки веток остальных агентов.
