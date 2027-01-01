# AutoMindAI — передача состояния проекта в новый чат
Дата актуализации: 2027-01-01

Основной репозиторий: https://github.com/denisa141-wq/AutoMindAI
Отдельный DevAgent: https://github.com/denisa141-wq/AutoMindAI-DevAgent

## 1. Источник истины и состояние GitHub

- Основная ветка: main.
- GitHub HEAD на момент подготовки handoff: 4122f5c1414f9a41fd5fb6cecb4d0a9e2a28cbb0.
- Предыдущий commit: 7d8294eccc20503bd6f37136ac256a9270e51c01.
- Последний commit исправляет ожидаемый статус APSDS Unix-domain IPC в Windows-тесте; тест использует compile-time guards для платформенной разницы.
- Branch protection для main на момент проверки отключён. Перед каждым обновлением повторно считывать HEAD и выполнять compare-and-swap; force-push запрещён.
- Канонические документы:
  - docs/ANDROID_PRIMARY_HOME_ARCHITECTURE_RU.md — Android-first архитектура и роли компонентов.
  - docs/DEVICE_FEDERATION_ARCHITECTURE_RU.md — федеративная сеть, peer fallback, identity и reconciliation.
  - docs/QWEN4_PROVIDER_INTEGRATION_RU.md — Qwen4-Max/Qwen3 и совместимость API.
  - docs/QWEN4_CONCURRENCY_FINAL_AUDIT_2026-12-31_RU.md — тестовая изоляция и решения по параллельной работе.
  - docs/DEVAGENT_INTEGRATION_STATUS_RU.md — AutoMindAI ↔ DevAgent.
  - docs/FINAL_LOCAL_MAIN_MERGE_2027-01-01_RU.md — интеграция Android 0.4.0, MHR и Bevy.
  - docs/agents.md — правила работы агентов.

GitHub Actions:
- AutoMindAI CI run 4599 для commit 4122f5c завершился успешно. Успешны Linux ASan+UBSan, Windows MSVC x64, Windows Win32 core, PostgreSQL 16/libpq integration, Linux CMake Debug/tests и Android debug build/upload.
- Отдельный Qt build run 3057: Linux Qt 6.12.1 configure/build/tests прошли; Windows Qt 6.12.1 собрался, но 2 из 120 CTest завершились ошибкой:
  - profile_controller_qt_test: ожидание canonical profile registry path не совпало с фактическим путём на Windows.
  - backup_controller_qt_tests: завершение с кодом 0xc0000409.
  Эти две ошибки нужно расследовать на Windows; не объявлять кроссплатформенную Qt-проверку полностью зелёной.

## 2. Цель и архитектурные границы

AutoMindAI — платформа AI-помощника для автомобильной диагностики, ECU-инженерии, памяти, обучения и мультимодального аватара.

Принятое архитектурное решение:
- Android — временная основная пользовательская оболочка и control surface.
- Desktop Qt остаётся подключённой операторской/интеграционной средой и не удаляется.
- UE5.6 остаётся тяжёлым avatar host и companion runtime.
- DevAgent — отдельный процесс-исполнитель разработки и фоновых задач, а не код, встроенный в Android UI или основной процесс.
- Серверные model/speech/memory services подключаются через явные адаптеры и credentials.
- Все установки (Android, Windows, Linux, серверы, агенты) должны быть полноценными доверенными peer-узлами. DevAgent — предпочтительный маршрутизатор/координатор, но не SPOF. При его отсутствии узлы должны использовать прямой маршрут, альтернативный peer/relay или durable outbox.

Основные архитектурные требования:
- Identity и device authorization обязательны; LAN discovery само по себе не означает доверия.
- Транспорт защищённый, payload и метаданные разграничены.
- Сообщения имеют message_id/idempotency key, срок действия, подтверждение и ограниченные retry/backoff.
- Повторная доставка и reconciliation не должны повторять уже выполненную операцию.
- Права задаются capability/allow-list; получение capability не равно автоматическому разрешению.
- Не допускать произвольного выполнения кода/команд, несанкционированного pairing, автоматического ECU flash/erase или небезопасного программирования блоков управления.
- Сохранить UI и memory integration; не переделывать уже завершённые интерфейсы без необходимости.

## 3. Android 0.4.0 — текущее состояние GitHub release

Официальные параметры Android:
- Package: com.automindai
- Version: 0.4.0
- versionCode: 4
- minSdk: 26 (Android 8)
- targetSdk: 36
- compileSdk: 37.0
- Production ABI: arm64-v8a; x86_64 применяется для эмулятора/CI.
- NDK pin: 27.2.12479018
- CMake pin: 3.22.1
- Java: 17
- Gradle wrapper: 9.9.4

В docs/FINAL_LOCAL_MAIN_MERGE_2027-01-01_RU.md зарегистрирован основной Bevy/MHR debug APK:
- Размер: 117,922,827 bytes.
- SHA-256: 5958153f8daf1b0977c473b80af748d5ea16775d27f40674a0fd682486b3eadd.
- APK v2 signature и zipalign проверены.
- APK содержит Android Bevy preview JNI (arm64-v8a), MHR LOD3/LOD6 GLB assets, Filament JNI и llama/ggml runtime.
- На GitHub Actions run 4599 Android debug build и upload завершились успешно.

Отдельно, в последнем доступном Termalin workspace была выполнена другая Android сборка:
- локальная main на тот момент: 8946dc53;
- APK: 12,885,810 bytes, SHA-256 16bfc85cffeacfdbfb1310fd746e9ebf79a9da25dfa4956f4fb02159eb1dc6d7;
- package com.automindai, version 0.4.0, versionCode 4, minSdk 26, targetSdk 36, compileSdk 37, ABI arm64-v8a/x86_64;
- локальный verifyAndPublishDebugApkArtifact прошёл, APK signature v2 прошла проверку;
- в этом меньшем APK были libllama и 2D/GIF assets, но не полный Bevy/MHR комплект основного GitHub-релиза.
Не подменять им canonical APK 117.9 MB без проверки ancestry/tree и artifact intent.

В более позднем Termalin workspace Gradle verification на коммите 8946dc53 завершился BUILD SUCCESSFUL:
- 155 Kotlin/JVM tests, 0 failures, 0 errors, 0 skipped;
- lint: 101 warnings, 0 errors;
- CMake собрал arm64-v8a и x86_64;
- debug APK проверен check_apk.py и apksigner (APK Signature Scheme v2).
Эти 155 тестов и небольшой APK относятся к отдельному рабочему дереву и не заменяют более свежие 172 теста/117.9 MB artifact, отражённые в GitHub docs.

Отдельный final merge report для основного GitHub source сообщает:
- 172 Kotlin/JVM unit tests passed, 0 failures/errors/skips;
- Python suite: 865 passed, 128 subtests passed;
- Android lint: 146 warnings, 0 errors;
- Bevy cargo fmt --check прошёл;
- Bevy cargo test --all-targets был заблокирован NFS object-file mapping failure (harfrust zero-length object, bevy_gltf SIGSEGV); его повторный прогон на локальном /tmp target cache был запланирован, итог здесь не подтверждён.

## 4. AI-модели и чат

### Android offline
- Qwen3 0.6B Q8_0 GGUF остаётся локальной моделью Android.
- Ожидаемый размер файла: 639,446,688 bytes.
- Закреплённый SHA-256: 9465e63a22add5354d9bb4b99e90117043c7124007664907259bd16d043bb031.
- Загрузчик проверяет размер и полный SHA-256; модель ставится атомарно с identity marker/rollback.
- Загрузка рассчитана на Wi-Fi; учитывается свободное место и hardware admission policy.
- Не менять hash/размер или удалять fallback при подключении более крупной облачной модели.

### Qwen4 cloud / server
- Основной cloud model ID: qwen4-max (Alibaba Cloud Model Studio).
- Открытая self-hosted альтернатива: qwen4-35b-a3b; GGUF требует llama.cpp с qwen4_moe и большой памяти/диска.
- Singapore endpoint template:
  https://{WorkspaceId}.ap-southeast-1.maas.aliyuncs.com/compatible-mode/v1
- API key создаётся для того же региона и не хранится в GitHub, исходниках или APK.
- На Android ключ хранится зашифрованным Android Keystore.
- На чистой Android установке cloud URL пуст; сначала работает локальная Qwen3. Qwen4 включается только после явного ввода Workspace ID и применения профиля.
- Старые установки с сохранённым ключом не перенаправляются автоматически; прежние endpoint/model сохраняются.
- Desktop Qt использует общий C++ OpenAICompatibleProvider, API key берётся из AUTOMINDAI_API_KEY; cloud fallback выключен по умолчанию.
- Qwen3-TTS — отдельный speech/TTS runtime, не часть Qwen4.

### Неподключённые возможности API
Текущая интеграция использует non-streaming OpenAI Chat Completions с model/messages и текстовыми ответами. Пока не считать реализованными:
- передачу изображений/видео из Android/Qt;
- streaming;
- Responses API conversation state;
- function/tool calling и цикл исполнения инструментов;
- model-managed web search;
- permissioned DevAgent LLM Gateway.
Qwen4-Max поддерживает эти возможности как сервис, но это не означает, что клиенты AutoMindAI уже поддерживают все протоколы.

## 5. Аватар, голос и память

Аватар:
- Android main avatar: Filament MHR renderer с GLB LOD assets.
- Bevy preview — отдельный экспериментальный экран, не подменяет автоматически основной аватар.
- 2D portrait/GIF fallback сохраняется на неподдерживаемом железе/ошибке renderer.
- Desktop Qt сохраняет avatar bridge; UE5.6 — отдельная тяжёлая среда для rig/animation.
- Полноценная проверка физического Android устройства, GPU/thermal поведения, lip-sync и Bevy screen запуска обязательна до заявления runtime-ready.

Голос:
- Android native SpeechRecognizer и Android TextToSpeech fallback доступны.
- Faster-Whisper/STT и Qwen3-TTS требуют настроенного speech gateway/подключённого backend и e2e проверки.
- Не заявлять потоковое аудио/STT/TTS готовыми только на основании UI или наличия интерфейсов.

Память:
- SQLite на Android — локальная/offline память и поиск заметок.
- PostgreSQL/Qdrant и семантическая синхронизация — подключаемые сервисы.
- Синхронизация должна быть idempotent, с retry/reconciliation и защищёнными credentials.
- Существующие UI/memory integration считать уже выполненными; не начинать их с нуля.

## 6. DevAgent

Отдельный GitHub repository: https://github.com/denisa141-wq/AutoMindAI-DevAgent
Текущий GitHub main на момент проверки: faebcac6e59f290a5fdd8549011700396d8e4368 (2026-12-27).

DevAgent — отдельный C++20 процесс:
- SQLite-backed durable scheduler; FIFO внутри priority, pause/resume, cancellation, recovery, bounded retry/backoff.
- Resource-aware dispatch; interactive workload protection; fail-closed при недостоверном telemetry.
- Allow-listed native handlers и restricted build/test engine; не интерпретировать task payload как shell/code.
- Linux sandbox: Landlock обязательный; Bubblewrap executor с namespace isolation; fallback при отсутствии sandbox не должен обходить политику.
- Runtime supervisor с ограниченным restart budget и watchdog.
- APSDS/Runtime Control, explicit authorization, reconciliation; submit не повторяется автоматически при неопределённом результате.
- Development flow: proposal/patch → diff inspection → policy checks → tests → explicit approval/controlled execution.

Параллельные тесты:
- В standalone DevAgent workspace на локальном коммите 7e2f036 были изолированы фиксированные temp paths: 83 пути в 17 тестовых файлах заменены PID + steady_clock + atomic sequence; extension сохраняется.
- Добавлен tests/test_temp_directory.hpp.
- Standalone Release build: 70 build steps, CTest 26/26.
- Два одновременных полных CTest запуска прошли по 26/26.
- Embedded copy в AutoMindAI/devagent/tests была синхронизирована (18 файлов, helper + 17 тестов), embedded Release build 70 steps, CTest 26/26; два параллельных прогона прошли.
- Этот local standalone commit 7e2f036 не подтверждён в удалённом AutoMindAI-DevAgent main faebcac6. В удалённом standalone tests/test_temp_directory.hpp на момент проверки отсутствовал. При восстановлении Termalin следует сравнить git ancestry/diff и отправить эти тестовые фикстуры в отдельном проверенном commit; не делать blind overwrite.

## 7. Параллельные тесты и история решений

Устранены конфликты общих временных каталогов:
- Основной AutoMindAI: 49 фиксированных temp path expressions в 36 C++ тестах переведены на unique_temp_path.
- Standalone DevAgent: 83 fixed paths в 17 тестовых файлах заменены уникальными путями.
- Embedded DevAgent tree синхронизирован с standalone тестами.
- Helper использует PID + steady_clock ticks + process-local atomic sequence; файловое расширение сохраняется.
- Проверено одновременное выполнение: основной проект 117/117 в двух параллельных CTest; standalone и embedded DevAgent 26/26 в двух параллельных CTest.
- Слияния local веток, зафиксированные ранее: Qt user settings isolation и Termux inspector/ZIP duplicate-name cleanup. Не импортировать старые ветки, которые удаляют third_party/llama.cpp, MHR assets, Android assets или тесты; сначала diff/stat и проверка ancestry.

## 8. Рабочие правила

Перед каждым существенным изменением:
1. Проверить GitHub main и все рабочие деревья/ветки/агенты.
2. Создать backup branch/bundle перед сложным merge/refactor.
3. Не перезаписывать или удалять код другого агента без анализа.
4. Объединять совместимые изменения, устранять причину ошибки, сохранять интерфейсы/зависимости.
5. Запускать релевантные unit, integration, CTest, Python, Kotlin, lint, packaging, APK signature/manifest checks.
6. Обновлять FILE_MANIFEST.txt и выполнять его check, где это требуется.
7. Фиксировать решения/ограничения/результаты в docs.
8. Не коммитить API keys, passwords, private user data, local environment secrets или ephemeral .nfs* files.
9. Не делать force-push и не выполнять массовое удаление stale branches; сначала проверять их diff.
10. Оставлять Android основной платформой, desktop Qt/UE5/DevAgent — companion/backend.

## 9. Текущая среда и блокеры на момент передачи

- Последний Termalin host был зарегистрирован как dsw-612299-7f749bdc56-r7479; в последнем hosts_list он был offline.
- Для восстановления: на сервере Linux выполнить sudo systemctl start termalin-agent; затем повторить hosts_list и сверить host identity/repository path.
- Старый Termalin host ID больше не действителен; не использовать его вслепую.
- Последнее известное локальное рабочее дерево AutoMindAI было на commit 8946dc53 и имело незакоммиченные Android lint-cleanup изменения; дерево не удалось повторно проверить после отключения сервера.
- SDK Manager завершил восстановление закреплённых Android components: API 37.0, Build Tools 37.0.0, NDK 27.2.12479018, CMake 3.22.1, Platform Tools и Emulator. Дополнительная установка API 37.2 / NDK 30 / CMake 4.4.5 / CLI Tools 24 / Google APIs x86_64 image шла, но финальный статус пакетов не подтверждён; при восстановлении проверить package directories и sdkmanager --list_installed, не запускать второй sdkmanager одновременно.
- Android Gradle OOM root cause: AGP 9.5.3 + Kotlin 2.2 + full lint при старом MaxMetaspaceSize=256m. Исправление на local commit 8946dc53: Xmx1g, MaxMetaspaceSize=768m, workers.max=1, parallel=false. GitHub gradle.properties уже содержит этот memory profile.
- GitHub/Dashboard доступен; Desktop Commander ранее был недоступен/лимиты исчерпаны. Использовать текущие доступные каналы, не обещать DC.
- Реальный Qwen4 request не выполнялся: нужен workspace-specific ID и API key Singapore. Никогда не создавать тестовые ключи и не включать реальные credentials в коммит.
- APK не установлен на физическое Android-устройство во время описанных server-side проверок.

## 10. Следующие задачи

1. Восстановить Termalin и сверить текущую локальную main с GitHub main 4122f5c; определить, какие local commits/uncommitted changes уже присутствуют в GitHub, а какие нет. Сохранить все worktrees и backups.
2. Убедиться, что Qt Windows failures устранены: профиль registry path (profile_controller_qt_test) и backup controller crash 0xc0000409. Сверить изменения user settings isolation и пути QStandardPaths/AppConfigLocation.
3. Сравнить standalone DevAgent local-only 7e2f036 с удалённым main faebcac6 и безопасно интегрировать 83 temp-path fixes.
4. Завершить Android lint technical cleanup (AndroidX test/documentfile dependency refresh, WorkManager range, manifest/icon/backup rules, test temp dir) только после проверки current main и полного Gradle gate.
5. Синхронизировать новый SDK package inventory; сохранить pinned NDK 27.2 / CMake 3.22.1 для воспроизводимой сборки.
6. На физическом Android устройстве проверить APK installation/startup, Filament MHR renderer, Bevy preview, 2D/GIF fallback, microphone/STT/TTS и local Qwen3 offline inference.
7. Получить Workspace ID/API key только от пользователя/его Model Studio console; выполнить тестовый Qwen4-Max Chat Completions без записи ключа.
8. Implement permissioned DevAgent LLM Gateway, streaming/Responses API, tool calling and multimodal routes в отдельном этапе с policy checks.
9. Continue reliable sync/retry/reconciliation, device federation and tests, without redoing already implemented UI/memory.

## 11. Стартовая фраза для нового чата

Продолжаем AutoMindAI. Прочитай docs/CHAT_HANDOFF_2027-01-01_RU.md, docs/FINAL_LOCAL_MAIN_MERGE_2027-01-01_RU.md и docs/QWEN4_PROVIDER_INTEGRATION_RU.md. Сначала сверь актуальный GitHub main и доступные рабочие деревья/ветки агентов; восстанови Termalin, когда сервер будет online. Не потеряй локальные незакоммиченные правки и standalone DevAgent 7e2f036. Продолжай интеграцию и проверки, сохраняя Android как основную платформу, Qt/UE5/DevAgent как подключённые компоненты.


---

## Latest standalone DevAgent GitHub state (2027-01-01)

- Standalone repository: https://github.com/denisa141-wq/AutoMindAI-DevAgent
- GitHub main at the latest handoff check: `6c41c2b1ed77da62148c8a77252aa77807581629`.
- Commit `fe63e20253467f4543599e8b57fdd2226207fcdf` adds `tests/test_temp_directory.hpp`, converts 94 fixed/dynamic temporary paths across 17 test files to unique per-invocation paths, and adds a standalone DevAgent handoff.
- Every one of the 17 remote test files was re-fetched after the update: all include the helper and all have zero remaining `temp_directory_path()` calls.
- New GitHub Actions run 478:
  - Linux: configure/build passed; CTest 24/26. Failures are existing sandbox/toolchain tests where Landlock/seccomp blocks the system `cc1plus` compiler subprocess (`posix_spawn: Permission denied`).
  - Windows: CMake configure passed; build fails in unchanged POSIX-only sources because `restricted_process_executor.cpp` includes `elf.h` and `build_test_engine.cpp` references `SIGXCPU/SIGXFSZ/SIGKILL` without Windows guards.
- These failures are recorded in `AutoMindAI-DevAgent/docs/SESSION_HANDOFF_2027-01-01_RU.md`. Do not declare standalone DevAgent CI green until these platform/sandbox issues are resolved without relaxing fail-closed security.
- Previous local offline Termalin runs passed standalone and embedded DevAgent CTest 26/26 twice in parallel; this local success does not replace the new GitHub Actions result.

## Main repository update after this handoff was first uploaded

- AutoMindAI GitHub main now points to `cd9f10f0da483a3fd6b00f74c7a8a4beccb8a3a8`; this includes the handoff document and its FILE_MANIFEST entry.
- CI for that manifest-fix commit is running in GitHub Actions at the time of this note. Re-check run 4607 (AutoMindAI CI) and run 3061 (Qt build) before claiming success.
- The previous run 4606 correctly exposed the missing `docs/CHAT_HANDOFF_2027-01-01_RU.md` manifest entry; a follow-up commit added it in the canonical UTF-8 byte-sorted position.


## 12. Server workspace paths and uncommitted edits that were not uploaded

Last known Termalin workspace layout:
- Main project checkout: `/home/admin/workspace/AutoMindAI-projects/AutoMindAI`
- Local root mirror: `/home/admin/workspace/AutoMindAI`
- Standalone DevAgent checkout: `/home/admin/workspace/AutoMindAI-projects/AutoMindAI-DevAgent`
- These paths were not revalidated after the Termalin connector went offline. After reconnect, inspect `pwd`, `git status -sb`, `git worktree list`, `git log --graph --oneline --decorate --all` in every repository before copying or merging anything.

Known pending/uncommitted Android lint cleanup in the last offline main checkout (local HEAD 8946dc53):
- `android/app/build.gradle.kts`: dependency bumps suggested by Lint: DocumentFile 1.1.0; AndroidX Test Runner 1.7.0; AndroidX Test Ext JUnit 1.3.0; Test Rules 1.7.0; Espresso 3.7.0.
- `android/app/src/main/res/values/colors.xml`: remove only the three Lint-confirmed unused color resources `automind_border_strong`, `automind_text_muted`, `automind_danger`.
- `android/app/src/test/java/com/automindai/ai/QwenModelDownloadTest.kt`: replace deprecated `createTempDir()` with `Files.createTempDirectory(...).toFile()`.
- Do not assume these exact edits are still absent from current main. Check the latest files first; apply only missing compatible differences, then run Android unit tests, lint, assemble and APK verification. These edits were not uploaded as code because the server was offline and they had not received a final post-edit verification gate.
- The untracked NFS handle file `.nfs00000000046751e200000003` was deliberately not uploaded, committed or deleted.

The Termalin connector id known at final check was `ed2f49e4-d933-4806-8f62-e8a9ba782f8d`, registered host name `dsw-612299-7f749bdc56-r7479`, but it reported offline. Re-enumerate hosts; do not rely on an older removed host id.
