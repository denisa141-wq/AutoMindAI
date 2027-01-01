# Комплексный аудит и инвентаризация AutoMindAI + DevAgent

Дата снимка: 2027-01-01.

## Базовые версии
- AutoMindAI: `main` = `850a664a9d773caaeef1b3ddb297d9ef27299e37`.
- Standalone DevAgent: `main` = `6c41c2b1ed77da62148c8a77252aa77807581629`.

Это структурная инвентаризация обоих полных Git trees и разбор основных актуальных GitHub Actions. Это не построчная ручная ревизия каждого исходного файла и не физический runtime-тест всех платформ. Резервные копии, релизные снимки и vendored зависимости учитываются отдельно от активного кода.

## 1. Инвентаризация AutoMindAI

Git tree: **3 810 объектов** — 3 163 файла и 647 каталогов. Дерево получено целиком, без truncation.

| Область верхнего уровня | Git tree entries | Примечание |
|---|---:|---|
| `third_party` | 1 463 | Внешние библиотеки и vendored код |
| `releases` | 519 | Исторические и релизные снимки |
| `docs` | 259 | Архитектура, инструкции, handoff и отчёты |
| `src` | 255 | C++ ядро, GUI и runtime |
| `tests` | 237 | C++/Qt и контрактные тесты |
| `tools` | 176 | Сборка, аудит и обслуживание |
| `android` | 176 | Android host, Kotlin/JNI/Gradle |
| `Unreal` | 71 | UE5 companion и аватарные assets |
| `server` | 33 | Memory/Speech gateways |
| `rust` | 20 | Rust runtime |
| `devagent` | 103 | Встроенная копия DevAgent |
| `backups` | 106 | Резервные копии |
| `.local-backups` | 112 | Локальные резервные материалы |
| `qml` | 4 | Qt Quick компоненты |

По расширениям: 616 `.cpp`, 320 `.hpp`, 379 `.py`, 113 `.kt`, 73 `.yml` и другие типы. В `.github/workflows` сосредоточены проверки Android, C++/Qt, Rust, аватара, MHR, Blender/Unreal и контрактов.

Основные подсистемы: Android; C++/Qt/QML; серверные шлюзы; Rust; embedded DevAgent; протоколы и federated modules; локальные модели/голос; MHR/Filament/Bevy и Unreal companion; тесты и инструменты QA.

## 2. Инвентаризация standalone DevAgent

Git tree: **99 объектов** — 46 файлов `.cpp`, 24 `.hpp`, 7 Markdown-документов, один CI workflow и вспомогательные CMake/deploy/third-party файлы. В CMake зарегистрировано 26 CTest целей.

Компоненты:
- SQLite durable scheduler, приоритеты, retry/backoff, pause/resume, cancellation и recovery;
- resource-aware dispatch и interactive workload protection;
- RuntimeHost, supervisor/watchdog и local RuntimeControl IPC;
- typed allowlisted task handlers и audit log;
- APSDS planning с explicit authorization;
- Linux restricted process executor с обязательным Landlock;
- Bubblewrap executor, который должен оставаться fail-closed при отсутствии prerequisites;
- read-only inventory/evolution QA и Build/Test Engine с отправкой результата только в review/rejected, без автоматического promotion в verified.

Встроенная копия в `AutoMindAI/devagent/` — отдельная копия исходников, а не доказательство синхронности со standalone repo. При синхронизации нужно сравнивать файлы и commit history обеих сторон.

## 3. Подтверждённые CI результаты и дефекты AutoMindAI

На AutoMindAI `main` SHA `850a664a...`:
- AutoMindAI CI — **success**;
- Qt 6.12.1 на Ubuntu — **success**;
- Qt 6.12.1 на Windows 2022 — **failure**;
- Windows CTest: 118 из 120 пройдено; упали `profile_controller_qt_test` и `backup_controller_qt_tests`.

Причины находятся в тестовых фикстурах:
1. `profile_controller_qt_test` создавал fixture в режиме `QIODevice::Text`, затем сравнивал байты с исходной LF-последовательностью. На Windows текстовый режим меняет окончания строк на CRLF. Исправление — записывать этот fixture без text mode.
2. `backup_controller_qt_tests` вручную помещал Windows native path с обратными косыми чертами в INI. Обратная косая черта является escape-символом в QSettings INI. Исправление — нормализовать separators в `/` перед записью и сравнивать с тем же представлением.

Обе правки внесены в отдельную ветку `audit/fix-windows-qt-fixtures-20270101`; это тестовые фикстуры, production-поведение контроллеров не менялось. Итоговое исправление считается подтверждённым только после зелёного CI.

## 4. Подтверждённые CI результаты и дефекты DevAgent

Последний проверенный CI run для standalone DevAgent `main` — `53109910728`:
- Ubuntu: сборка прошла, CTest **24/26**; падают `automindai_restricted_process_executor_tests` и `automindai_build_test_engine_tests`.
- Windows: compile failure из-за Linux-only `elf.h` и незащищённых ссылок на `SIGXCPU/SIGXFSZ/SIGKILL`.

Подробности:
1. Restricted executor test: проверка allowlisted `/usr/bin/printf` не завершилась с ожидаемым кодом 0. Child setup сводит несколько ошибок к generic exit 125. Лог не определяет, какой конкретно этап подготовки отказал. Требуется stage/errno диагностика и устранение первопричины; расширять filesystem permissions нельзя.
2. Build/Test Engine test: fixture жёстко прописывает GCC 13 helper path, хотя runner использовал GCC 15 (`/usr/libexec/gcc/x86_64-linux-gnu/15/cc1plus`). Из-за несовпадения точного executable allowlist компилятор не запускает `cc1plus` (Permission denied). Нужно разрешать только точные реально используемые helper binaries, полученные из текущего toolchain, а не давать произвольное исполнение из `/usr`.
3. PR #84 (`fix/platform-guards-restricted-executor-20270101`) содержит узкие исправления платформенной компиляции: ELF header перенесён под Linux guard, signal checks условно компилируются при наличии макросов. На момент аудита Ubuntu job PR #84 всё ещё падал на двух Linux tests, Windows job ещё выполнялся. PR не считается полностью проверенным или готовым к merge.
4. PR #85 — документирующий recovery handoff; он не включает platform guard fixes и не является заменой PR #84.
5. Наличие Landlock/Bubblewrap capability зависит от ядра и конфигурации целевого хоста. Unit tests сами по себе не доказывают изоляцию на конкретном сервере; если политика недоступна, выполнение должно fail closed.

## 5. PR и ветки

На момент снимка в AutoMindAI открыты PR #513–#521; у части ранних PR base SHA устарел. PR #517 основан на старом main SHA `5ff11ca...`, поэтому не принимать его за актуальную основу без rebase/reconciliation. PR #519/#520 содержат отчётные изменения, PR #521 — DevAgent recovery handoff.

В standalone DevAgent открыты PR #83, #84 и #85. PR #83 основан на старой версии main `faebcac...`; перед интеграцией сравнить diff с текущим main и PR #84. Нельзя считать fix готовым по названию PR.

## 6. Пройдённые и непроверенные границы

Подтверждённые checks на соответствующих SHA: AutoMindAI main CI, Linux Qt build, Android APK/instrumentation, отдельные avatar contract и MHR checks. Результаты действительны только для соответствующих SHA/run; после изменений требуется свежий CI.

Не подтверждены полноценные runtime-проверки:
- установка Android 0.4.0 на физическом ARM64 устройстве, offline first-run с моделью, GPU/thermal, звук и длительная синхронизация;
- Qwen3/Qwen4 реальные inference и gateway end-to-end;
- STT/TTS на реальной речи, lip-sync и длительный playback;
- Windows service/runtime для standalone DevAgent и Linux host deployment/recovery/watchdog на актуальном сервере;
- Landlock/Bubblewrap на целевом хосте и negative sandbox escape tests;
- Blender/UE5 runtime импорт/анимация на целевом оборудовании;
- автомобильные протоколы за пределами документированной основы OBD-II/ELM327. OEM DTC, scaling live-data, actuator tests, coding, ECU flash/write не следует считать реализованными.

## 7. План исправления

**P0**
1. Завершить Windows Qt fixture fixes и получить зелёный Qt matrix.
2. Завершить platform guard PR #84 после прохождения Windows CI.
3. Добавить точный child setup stage/errno reporting в restricted executor; локализовать exit 125 без ослабления Landlock/seccomp.
4. Исправить toolchain helper resolution в Build/Test test/config; проверять каждый бинарник по canonical path и ограниченному allowlist.

**P1**
1. Сравнить standalone `AutoMindAI-DevAgent` с embedded `AutoMindAI/devagent`, сохранив отличающиеся изменения обеих сторон.
2. Сформировать machine-readable inventory JSON с путём, типом, компонентом и тестовым gate; исключить повторный учёт vendored, releases и backups.
3. Проверить документы и имена файлов с mojibake; не переименовывать до проверки исходной кодировки и ссылок.
4. Обновить отчёты Android 0.4.0 свежими CI и on-device evidence.

**P2**
1. End-to-end tests retry/reconciliation, offline-to-online recovery и федерации при недоступном DevAgent.
2. Soak/fault-injection тесты runtime/scheduler, sandbox и backup restore.
3. SBOM/license/dependency и secrets scanning для first-party дерева и vendored компонентов.

## 8. Безопасность и сохранность

- Исправления находятся в отдельных ветках; `main` не изменялся.
- Не ослаблять Landlock/seccomp, не включать произвольное исполнение и не интерпретировать task payload как shell-команды.
- Не включать автоматический source patch/merge в DevAgent до выполнения review/build/test/policy gates.
- Не модифицировать MHR, anatomy, skeleton, rig и deformation assets без специализированных проверок.
- Не расширять automotive функции до ECU write/flash/actuator без отдельного safety review.
- Сохранять Android как основной user-facing host; Qt, UE5 и standalone DevAgent остаются связанными компонентами.
