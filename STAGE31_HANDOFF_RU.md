# AutoMindAI 0.4.0 — Stage31: готов к проверке и интеграции в main

Дата подготовки: 30 декабря 2026 года.
Статус пакета: **готов к передаче на проверку и подготовке интеграции в main**.
Это не отметка об уже выполненном merge и не подтверждение прохождения всех release-gates.

## Что передаётся

- Единый исходный кандидат AutoMindAI 0.4.0 на основе снимка `main` `c5998c46def33c18d51a2504e5a254b4308e21a2`.
- Изменения Android и серверных шлюзов, Stage29 memory/sync и Stage30 guarded overlay для PR #513.
- Сохранённые каталоги Qt/QML, UE5, DevAgent, `src`, `modules`, `protocol` и другие компоненты исходного монорепозитория. DevAgent не изменялся; отдельный архив DevAgent не добавлялся.
- Обновлённый малоресурсный Gradle-профиль: heap 512 MiB, metaspace 256 MiB, один worker, parallel=false.
- Отчёты аудита, тестирования, интеграции и `FILE_MANIFEST.txt`.

## Результаты локальной проверки

- 855 Python-тестов пройдены.
- 2 теста пропущены: для них нужны работающие внешние сервисы.
- Speech Gateway и Memory Gateway: 43/43.
- Stage28/Stage29 и Gradle integration regressions: 34/34.
- Основной Python-набор проекта, training_engine и tools: 738 passed, 116 subtests.
- Experimental memory adapter: 35 passed, 2 skipped.
- llama.cpp gguf-py: 5/5.
- Python compileall, Android Manifest XML, `sh -n android/gradlew`, проверка Stage30 patch и `FILE_MANIFEST.txt`: пройдены.
- CMake Release configure: пройден на GNU C++ 14.2.0 / CMake 3.31.6 / Ninja.
- Полная сборка всех доступных non-Qt целей Release: пройдена; собраны `automind_core`, CLI `automindai` и все зарегистрированные C++/contract test targets.
- CTest: 104/104 PASS (включая память, синхронизацию, OBD-II/ELM327/ISO-TP, голосовые и avatar contracts, безопасность, CLI).
- Повторная команда `cmake --build` после сборки: `ninja: no work to do`.
- ZIP integrity: проверяется после обновления этого Stage31-архива.

## Блокирующие проверки перед фактическим merge в main

1. Получить актуальный Git checkout целевой ветки и проверить `git status`, HEAD и все изменения других агентов.
2. Применить Stage30 overlay только к точной целевой ветке PR #513 (`d54e8129c12361fee0062f9aac163c4d454cbb0c` или проверенному потомку), выполнить guarded helpers, проверить конфликты и пересечения файлов.
3. Выполнить `git diff --check`, обновить и проверить манифест, повторно прогнать серверные и регрессионные тесты.
4. Выполнить полноценные Android Gradle/APK/NDK сборки, unit/instrumentation на эмуляторе и ARM64 устройстве.
5. Провести Qt/Windows CI и GUI/QML smoke tests: Qt 6 отсутствует в текущей Linux-среде, поэтому desktop GUI здесь не собирался.
6. Выполнить Android Gradle/APK/NDK build и instrumentation на эмуляторе и ARM64 устройстве.
7. Проверить live PostgreSQL/Qdrant, TLS, STT/TTS и модельный inference; отдельно проверить локальный режим без сети с установленными GGUF-весами.
8. Только при зелёных проверках создать резервную точку отката и выполнить согласованное слияние в `main`.

## Ограничения пакета

- Архив не содержит `.git`-истории и не является готовым Git-коммитом.
- Точный checkout PR #513 отсутствовал в рабочем окружении; полный `git apply` непосредственно на этой ветке не подтверждён.
- Android SDK/NDK и Gradle distribution отсутствовали: APK 0.4.0 не собран и не проверен на устройстве.
- C++ Release build всех доступных non-Qt целей успешно завершён; CTest 104/104 PASS. Qt GUI не строился, поскольку Qt 6 не установлен.
- Blender runtime (`bpy`) и live PostgreSQL/Qdrant окружение отсутствовали.
- GGUF-веса Qwen3 не включены в пакет; их необходимо отдельно получить и проверить по закреплённому SHA-256.

## Правила передачи

Рассматривать этот архив как единый исходный кандидат для аудита/интеграции, а не распаковывать поверх рабочего репозитория без резервной копии и проверки diff. Не удалять или заменять существующие изменения других агентов. GitHub write-операции этим пакетом не выполнялись; перед любым push/PR/merge требуется отдельное разрешение пользователя и успешное закрытие блокирующих проверок.
