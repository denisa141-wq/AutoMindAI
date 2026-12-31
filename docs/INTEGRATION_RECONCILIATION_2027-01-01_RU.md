# AutoMindAI — сверка и объединение серверных разработок

Дата проверки: 2027-01-01 (время сервера, UTC+08:00).

## Итоговая база Android 0.4.0

Серверная интеграционная копия до сверки находилась на c5998c46 и содержала Android versionCode 2 / versionName 0.2.0. Это не была целевая версия проекта.

В качестве более полной основы выбрана проверенная Stage44 source-audit ветка:
- Stage44 commit: adc78b91731069dab6745e62c02a7c07b71c6404;
- исходный bundle: AutoMindAI-0.4.0-STAGE44-INTEGRATION.bundle;
- source ZIP прошёл SHA-256 и ZIP CRC проверки;
- Stage44 bundle содержит 3039 tracked files; серверная исходная копия содержала 1546;
- Stage44 дерево имеет 1505 дополнительных путей и 68 отличающихся файлов относительно старой серверной версии.

Истории Stage44 и старой серверной копии не имеют общего Git ancestry: Stage44 был собран как отдельный интегрированный snapshot. Поэтому Stage44 переносится как проверенный source overlay, а не как прямой git merge. При переносе не удалялись файлы старой серверной копии.

В Stage44 выбрана версия Android:
- versionName 0.4.0;
- versionCode 4;
- minSdk 26, targetSdk 36, compileSdk API 37;
- NDK 27.2.12479018;
- Gradle wrapper 9.9.4 и Android Gradle Plugin 9.5.3.

## Перенесённые компоненты

Stage44 включает и расширяет текущую серверную реализацию:
- Android DeviceFederationRuntime, AvatarRelay и синхронизацию памяти через MemorySyncWorker / RemoteSemanticMemoryGateway;
- очередь знаний, повторные попытки, политику синхронизации и обработку конфликтов;
- локальный Qwen3 0.6B Q8_0 GGUF runtime с закреплёнными revision, размером и SHA-256;
- проверку модели по полному SHA-256, sidecar identity, восстановление после прерванной установки и проверку перед native load;
- SpeechEngineGateway для Faster-Whisper STT и Qwen3-TTS, HTTPS и bearer-token validation;
- Android UI/voice/avatar integration, Android instrumentation tests;
- artifact registry, build lifecycle tools, QA/validation tools, memory и speech gateway services;
- обновлённые QML/Qt/voice/viseme и Unreal companion contracts.

Qwen3 model:
- revision 23749fefcc72300e3a2ad315e1317431b06b590a;
- файл qwen3-0.6b-q8_0.gguf;
- размер 639446688 байт;
- SHA-256 9465e63a22add5354d9bb4b99e90117043c7124007664907259bd16d043bb031.

## Сохранённые серверные изменения

До Stage44 overlay создан резервный bundle:
 /home/admin/workspace/.automindai-integration-safety-20270101T0015/pre-stage44-overlay.bundle

Сохранены:
- семь реальных Meta MHR FBX LOD-файлов из серверной интеграции;
- Landlock compatibility fix и тестовый fail-closed guard в DevAgent;
- серверные файлы и релизные материалы, которых не было в Stage44 tree;
- журнал сверки и резервные Git bundles.

Все семь FBX имеют реальные бинарные данные, а не LFS pointer-файлы. Их размеры и SHA-256 совпадают с MHR_FBX_SHA256_MANIFEST.json Stage44. Файлы не заменялись и не пересоздавались.

Встроенный DevAgent Stage44 совпадает с серверной интеграционной версией, кроме двух файлов Landlock, для которых сохранены совместимые определения ABI v2/v3 и тестовый guard. Отдельный DevAgent main faebcac содержит Windows named-pipe transport; соответствующий код уже присутствует во встроенной копии. Старый diverged commit 3b49c81 повторно не накладывался.

## Исторические ветки и конфликтная сверка

Проверены локально сохранённые refs без сетевого обращения к GitHub:
- интеграционный репозиторий: 226 refs origin, у 173 есть patch-уникальные коммиты относительно старого main;
- отдельный DevAgent: 84 refs origin, у 68 есть patch-уникальные коммиты относительно его main.

Эти refs преимущественно относятся к 7–25 декабря и являются историческими snapshot-ветками. Прямое слияние опасно: например, feature/android-apk-chat-mvp относительно текущей интеграционной версии удаляет 433 пути, включая более поздние federation, avatar relay, storage и runtime компоненты. Ветка feat/task-runtime отдельного DevAgent также является более старым snapshot и удаляет значительный объём более поздних runtime/build-test файлов.

Эти ветки не объединялись массово. Stage44 выбран как более поздняя целостная основа; старые refs оставлены без изменений для возможного выборочного переноса уникальных функций.

Отдельный Stage40 patch содержит экспериментальный DurableSyncInbox с default-deny trust provider, но без production-интеграции в DeviceFederationRuntime. Его не включали в активный runtime, чтобы не обходить проверку pairing key/consent. Это остаётся отдельным security gate.

## Исправления совместимости DevAgent

На сервере Ubuntu 22.04 используется Linux kernel 5.10.134 и старый linux/landlock.h без compile-time определений Landlock ABI v2/v3 (REFER, TRUNCATE). Добавлены UAPI-совместимые битовые определения с сохранением runtime ABI guard.

Ядро возвращает ENOSYS на landlock_create_ruleset. Продуктовый executor сохраняет fail-closed поведение. Тестовый набор обнаруживает отсутствие Landlock, выполняет доступные проверки валидации и проверяет блокировку запуска процесса; sandbox не ослаблялся.

## Проверки Stage44

- CMake Release configure/build с AUTOMINDAI_BUILD_DEVAGENT=ON завершён.
- CTest: 131/131 passed.
- Python: 820 passed, 116 subtests passed; 2 предупреждения (Starlette/httpx deprecation и намеренно дублирующий ZIP entry в тесте).
- DevAgent Landlock совместимость проверена на фактическом kernel 5.10.134.
- Семь MHR FBX SHA-256 и размеры совпадают с manifest.
- git bundle и source ZIP Stage44 прошли проверки целостности.

## Оставшиеся release gates

- Android Gradle/APK ещё не собран. Сервер не имел JDK/Android SDK/NDK; попытка установить JDK 21 через настроенный Ubuntu mirror остановилась на 404 пакетов. Gradle/AGP требования зафиксированы в проекте; Android SDK API 37, Build Tools 36.0.0 и NDK 27.2.12479018 ещё требуется установить.
- Физический запуск Qwen3 на Android-устройстве и проверка локальной генерации не выполнены.
- Qt 6 и Unreal Editor на сервере отсутствуют; соответствующие GUI/UE5 runtime проверки не выполнялись.
- Stage40 DurableSyncInbox остаётся отдельным gated candidate до интеграции доверия устройства, подписи и согласия.

## Правила слияния

- Не выполнять push/pull/PR/merge через GitHub в рамках этой проверки.
- Не использовать Desktop Commander.
- Не удалять старую серверную ветку, резервные bundles, MHR FBX или отдельный DevAgent.
- Следующий релизный шаг: установить Android toolchain, выполнить Gradle unit tests и assembleDebug, проверить ABI и локальную генерацию на физическом устройстве.

## Дополнение 2027-01-01 — сверка дополнительных рабочих копий и повторная проверка

### Сверка исходников
- Отдельная серверная копия /home/admin/workspace/AutoMindAI находилась на main commit 75e1de8 от 2026-12-26. Все 1408 отслеживаемых путей этой копии уже присутствуют в unified tree; уникальных отслеживаемых файлов, отсутствующих в unified tree, не обнаружено.
- Для четырёх файлов, относящихся к защите загрузки зависимостей (artifact downloader и release resolver вместе с тестами), SHA-256 исходной копии и unified tree совпадают. В частности, исправление PR #512 уже присутствует; повторное наложение старого snapshot не требуется.
- Отдельный DevAgent main на faebcac содержит 84 файла. Все 84 пути есть во встроенном devagent/; 82 файла совпадают побайтно. Два различия оставлены намеренно: встроенная версия добавляет compile-time UAPI-биты Landlock ABI v2/v3 и тестовый fail-closed guard для ядра без Landlock. Эти исправления не заменялись более старой версией.
- Ветка sandbox/pr-513 содержала отдельный документ docs/ANDROID_QWEN3_MIGRATION_GATE_RU.md. Документ добавлен в unified branch без переноса старого snapshot-кода; он фиксирует проверяемые release gates Qwen3 и сохранение legacy Qwen2.5.

### Повторные проверки на текущем unified tree
- PYTHONPATH=. /tmp/automindai-stage44-venv/bin/python -m pytest -q training_engine/tests: **54 passed**, одно предупреждение Starlette/httpx deprecation.
- Полный Python suite: **820 passed, 116 subtests passed**, два предупреждения (Starlette/httpx deprecation и намеренно дублирующаяся ZIP-запись в тесте).
- CMake Release configure + build с AUTOMINDAI_BUILD_DEVAGENT=ON: **PASS**.
- CTest на свежей сборке: **131/131 passed**.
- При конфигурации не найден Qt 6.2+ с Qt Network, поэтому desktop GUI target отключён. ONNX Runtime GenAI provider не включался, так как optional SDK не запрашивался.

### Оставшиеся ограничения
- Android Gradle/APK build всё ещё не подтверждён: JDK/Android SDK/NDK не установлены; предыдущая попытка установки JDK 21 завершилась ошибкой Ubuntu mirror 404. Никакой APK не объявляется готовым.
- Физический Android/Qwen inference, Android instrumentation на устройстве, Qt GUI runtime и Unreal Editor runtime не проверялись.
- Настоящее обучение SFT/DPO на реальных данных и GPU не выполнялось. Training Engine contract/unit tests проходят; ML-зависимости и доступное CUDA-оборудование для реального обучения не подтверждены.
- DurableSyncInbox остаётся security-gated candidate до production trust provider, pairing key и consent integration.

### Итог объединения
- Рабочая ветка: integration/unified-server-20270101.
- Последовательность содержит Stage44 unified source overlay, сохранённые серверные DevAgent/Landlock fixes и Qwen3 migration gate documentation.
- Все операции выполнены локально на сервере через Termalin. GitHub push/pull/PR/merge и Desktop Commander не использовались.
- Перед окончательной упаковкой проверены manifest и чистота Git working tree.
