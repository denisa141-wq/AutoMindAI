# AutoMindAI 0.4.0 — единый кандидат для GitHub

## Состав

- Полный монорепозиторий взят из снимка `main` (SHA `c5998c46def33c18d51a2504e5a254b4308e21a2`).
- Android-код, серверные шлюзы, pinned `third_party/llama.cpp`, резервные копии и проверки наложены из Stage29. В Android сохранены Qwen3 0.6B runtime, локальная модель, Speech Gateway (Faster-Whisper/Qwen3-TTS), SQLite memory outbox, WorkManager, retry/quarantine и reconciliation.
- Существующие каталоги Qt/QML, Unreal/UE5, `src`, `modules`, `protocol`, `devagent` и остальные компоненты базового монорепозитория сохранены; отдельный загруженный архив DevAgent не импортировался и его код не менялся.
- Из Stage30 добавлены безопасный PR #513 overlay patch, guarded Gradle/MainActivity integration helpers и merge-readiness материалы.
- Три файла `AutoMindAI-0_4_0-FIXED*.zip` совпали по SHA-256; в качестве источника использован один экземпляр.

## Важное ограничение по PR #513

Этот ZIP — единый исходный кандидат и пакет интеграции, но не Git-коммит и не выполненный merge в GitHub. Исходная полная копия монорепозитория основана на снимке `main` (`c5998c46def33c18d51a2504e5a254b4308e21a2`), а Stage29 применён к Android/server поверх неё. Точный checkout PR #513 (`docs/android-qwen3-migration-gate`, проверенная основа `d54e8129c12361fee0062f9aac163c4d454cbb0c`) в рабочем окружении отсутствовал. Поэтому уникальные изменения PR #513 не считаются объединёнными с этим архивом. Stage30 patch намеренно не перезаписывает 13 PR-изменённых путей; отдельные guarded helper-скрипты делают ограниченные вставки в MainActivity и Gradle, проверяют ветку/base и создают резервные копии. Для реального PR patch нужно применять на точном checkout PR #513, а не поверх этого snapshot без анализа. Архив не содержит `.git`-истории: его следует использовать как исходный кандидат/набор изменений внутри настоящего Git checkout.

## Проверки, выполненные для этого кандидата

| Проверка | Результат |
|---|---:|
| Speech Gateway + Memory Gateway | 43/43 PASS |
| Stage28 memory sync / WorkManager regressions | 14/14 PASS |
| Stage29 atomic delete / legacy backfill regressions | 15/15 PASS |
| Gradle overlay helper tests | 5/5 PASS |
| Python `compileall` для `server` | PASS |
| AndroidManifest XML parse | PASS |
| `sh -n android/gradlew` | PASS |
| Ограниченный Gradle профиль для 1 ГБ RAM (512 МБ heap, 1 worker, parallel=false) | PASS (static config) |
| Stage30 patch `git apply --check` на чистом снимке `main` | PASS |
| ZIP integrity | PASS (unzip -t) |
| Полный Python suite `tests/` (кроме Blender-only) + `training_engine/tests` + `tools/tests` | 738/738 PASS, 116 subtests |
| Experimental Python memory adapter | 35 PASS, 2 SKIP (live-service dependent) |
| llama.cpp `gguf-py` tests | 5/5 PASS |
| CMake Release configure | PASS |
| CMake Release native build (all available non-Qt targets) | PASS — `automind_core`, CLI `automindai` and all registered native/contract test targets built with GNU C++ 14.2.0 |
| CTest full registered suite | 104/104 PASS |
| Qt desktop GUI / QML build | BLOCKED — Qt 6 is not installed in the current Linux environment; requires Qt CI/host validation |
| Blender integration tests | BLOCKED — `bpy` module/Blender runtime unavailable |

## Незакрытые gates

Android Gradle/APK/NDK build, instrumentation на эмуляторе и ARM64 устройстве, Qt/Windows CI, точное применение Stage30 patch к фактическому checkout PR #513, live PostgreSQL/Qdrant и end-to-end TLS/model inference должны быть выполнены в целевой CI/окружении. Они не объявляются пройденными этим архивом. Для локального Qwen3 runtime модель GGUF не вшита в ZIP; сначала требуется получить и проверить модель по закреплённому SHA-256, после чего inference может работать без сети.

Перед merge: проверить `git status`, применить Stage30 overlay на фактической ветке PR #513, регенерировать `FILE_MANIFEST.txt`, выполнить `git diff --check`, `python server/run_tests.py`, `python -S -m compileall -q server`, Android unit/instrumentation, Android/NDK build и Qt/Windows CI. Не открывать merge при красных checks или конфликте интерфейсов.

## Исключённые данные

Отдельный архив DevAgent не включён по указанию пользователя. Загруженный OCI audit log не включён: в нём присутствуют временные session credentials и идентифицирующие данные.


## Исправление по результатам повторного аудита

В исходном кандидате Gradle был настроен на heap 2 ГБ, metaspace 768 МБ и два параллельных worker. Это противоречило ограничению целевого сервера около 1 ГБ RAM и могло приводить к OOM. Настройки исправлены в `android/gradle.properties` и в Stage30 patch: heap 512 МБ, metaspace 256 МБ, один worker, `org.gradle.parallel=false`; Gradle build cache и AndroidX сохранены. Это ресурсный профиль, а не доказательство успешной Android-сборки.


Дополнительный локальный прогон повторного аудита: всего 855 Python-тестов PASS (43 gateway + 29 Stage28/29 + 5 integration helper + 738 repository/training/tools + 35 experimental memory adapter + 5 llama.cpp gguf-py); 2 теста пропущены из-за отсутствия live-service окружения. Blender tests не вошли в этот итог, так как `bpy` недоступен.

Stage31 native verification (2026-12-30): CMake 3.31.6 Release configure PASS; GNU C++ 14.2.0 full build of all available non-Qt targets PASS; `automind_core` static library and `automindai` CLI linked successfully; CTest 104/104 PASS. Qt 6 was not installed, so the desktop GUI/QML target was disabled by CMake and is not included in this result. This supersedes the earlier interrupted local C++ build attempt. Android Gradle/APK/NDK and device tests remain unverified because Android SDK/NDK/Gradle distribution are unavailable in this environment.


## Stage32 — Android build-gate corrections (30.12.2026)

В Android build конфигурации найден риск несовпадения API 37 SDK path: SDK Manager публикует пакет `platforms;android-37.0`, поэтому `compileSdk` теперь задаёт `release(37) { minorApiLevel = 0 }`. В workflows APK и instrumentation явно закреплены NDK `27.2.12479018` и CMake `3.22.1`; основной CI workflow уже содержал эти версии. `android/gradlew` восстановлен с Unix mode `0755`. Добавлены четыре static regression tests для защиты этих контрактов.

Повторная проверка: 859 Python-тестов PASS, 2 SKIP (live-service dependent), 116 subtests; C++ Stage31 CTest 104/104 PASS. Wrapper запущен, но Gradle 9.9.4 не скачался из-за `UnknownHostException: services.gradle.org`; Android SDK/NDK отсутствуют. Следовательно APK, Android unit/instrumentation и ARM64 сборка всё ещё не подтверждены. Слияние в main не выполнялось. Подробности — `STAGE32_HANDOFF_RU.md`.
