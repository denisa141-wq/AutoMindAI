# AutoMindAI — аудит и устранение дефектов (31.12.2026)

## Исходное состояние и безопасность

- Проверенная исходная `main`: `fd93674f930b480f95973de746aad56ae6d771cc` (`docs: record fresh server merge verification`).
- Перед изменениями создана и проверена резервная Git bundle-копия `main`: `/home/admin/workspace/.automindai-safety/main-pre-repair-20261231.bundle`.
- SHA-256 резервной копии: `fedd3f6237bcc941c789af97959a08c11cf99b2b81de54299f6e24c6f506b064`.
- Незакоммиченный `.nfs00000000046751e200000003` оставлен без изменений и не включается в коммиты.
- GitHub операции (fetch/pull/push/PR/merge) не выполнялись. Слияние выполняется только в локальный `main` на сервере.

## Инвентаризация веток и совместимости

- Основные интеграционные ветви Android 0.4.0, Qt 6.2, desktop avatar/gaze, UE MHR и Stage46 DevAgent уже являются частью текущей истории `main`.
- Кандидат `sandbox/avatar-audit-20270101` не переносился: его hook на агрегатную задачу `assembleDebug` устарел относительно реализации `main`, которая привязывает резервирование/регистрацию к реальной задаче упаковки `packageDebug` и проверяет состояние её outputs. Ветку сохранена.
- Кандидат `sandbox/pr-513` (Qwen3 migration) не переносился повторно: семь сравниваемых Android implementation/test-файлов побайтно совпадают с текущей `main`. Его кодовые изменения уже интегрированы.
- Несколько зарегистрированных worktree `/tmp/automindai-*` отмечены Git как prunable, поскольку каталоги отсутствуют. Ни worktree, ни ветки не удалялись; их ссылки сохранены для последующего разбора.

## Исправления этого аудита

### Android 2D avatar

- Найден повреждённый файл `android/app/src/main/res/drawable-nodpi/assistant_portrait_speaking.jpg`: JPEG заголовок объявлял 320×73, но строгая загрузка декодера завершалась `broken data stream`.
- Восстановлен Android-ресурс из канонического четырёхкадрового файла `assets/assistant_portrait_speaking.jpg`.
- Оба ресурса строго декодируются как JPEG 320×73 и имеют SHA-256 `f7e38327741eaf3c0bd0e3c8ad6ae04db368b154d106766dab793375d1c0c40a`.
- Добавлен регрессионный тест `test_android_speaking_sprite_matches_the_canonical_decodable_asset`, проверяющий точное совпадение байтов и целостность JPEG-маркеров.

### DevAgent — изоляция тестовых запусков

- Выявлена гонка в `tests/developer_agent_tests.cpp`: все процессы использовали один фиксированный каталог `/tmp/automindai-developer-agent-test`, а каждый запуск удалял его при старте.
- При параллельном запуске двух экземпляров это приводило к удалению журнала другого процесса и случайному падению `restore()`.
- Тест изолирован уникальным каталогом на запуск с использованием монотонного временного значения. Runtime-логика и политика исполнения не менялись.
- Изменение зафиксировано отдельно в DevAgent local `main`: `8b3c0ef` (`test(devagent): isolate concurrent test workspaces`), поверх уже интегрированного `805e75e`.
- Перед исправлением DevAgent создана проверенная bundle-копия: `/home/admin/workspace/.automindai-safety/devagent-main-pre-repair-20261231.bundle`.
- SHA-256: `310aacaf6dfbb1507bcedaaf4c86e8189787769f47f2fe2b23e3f4f890212d6d`.

## Проверки

- Python: `PYTHONPATH="$PWD" pytest -q` — **846 passed**, **116 subtests passed**, 1 ожидаемое предупреждение о дублирующейся записи в тестовом ZIP-fixture.
- Android avatar regression target: **7 passed**.
- Manifest: `python3 tools/update_file_manifest.py --check` — `FILE_MANIFEST.txt is current`.
- `git diff --check` — успешно.
- Изображения: строгая загрузка Pillow прошла для корневого и Android JPEG; кадры спрайта различаются.
- DevAgent: Release CMake/Ninja build — все 70 шагов успешно; CTest — **26/26 passed**.
- DevAgent parallel regression: два одновременных запуска `automindai_developer_agent_tests` оба завершились с кодом 0 после исправления.
- Android Gradle unit tests / новый APK: на момент записи отчёта выполнение ограничено подготовкой нового сервера (длительная загрузка Gradle 9.9.4 и установка отсутствовавших Android SDK API 36 / Build Tools 36.0.0). До успешного завершения этих задач новый APK не объявляется собранным или проверенным. Предыдущий APK не обновлялся и не переобозначался как свежий.
- Физическая установка и проверка на реальном Android-устройстве не выполнены в рамках этого аудита.

## Принятые решения

- Не сливать повторно уже интегрированные Qwen3 изменения.
- Не переносить устаревшие Gradle hooks из старой ветки.
- Не удалять незавершённые ветки/worktree и не менять DevAgent runtime.
- Коммиты остаются локальными; удалённые репозитории не изменялись.
