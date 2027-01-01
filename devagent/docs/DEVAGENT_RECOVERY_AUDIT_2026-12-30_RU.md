# AutoMindAI DevAgent — recovery и hardening отчёт

**Обновлено:** 2027-01-01
**Статус:** Stage 1 реализован в изолированной серверной worktree и закоммичен; в main не слит, production service не развёрнут.
**База:** `6e7a3ae` (`merge(android): isolate WorkManager jobs and add launcher assets`).
**Commit:** `8c19fed` (`feat(devagent): harden toolchain discovery and quarantine retries`).
**Ветка:** `work/devagent-autonomous-coding-20270101`.

## Сохранность исходной версии и параллельной работы

- Создана резервная ветка `backup/devagent-pre-coding-20270101-0032` и проверен Git bundle `/home/admin/AutoMindAI-devagent-pre-coding-20270101-0032.bundle`.
- Разработка ведётся в отдельной worktree `/home/admin/worktrees/devagent-autonomous-coding`; основная рабочая копия не использовалась для DevAgent-правок.
- Незакоммиченные Android-изменения других агентов в основной worktree сохранены без редактирования и без слияния.
- Защищённые MHR/anatomy/skeleton/skin-weight и automotive safety области не затрагивались.
- GitHub операции, push, PR, merge и production deployment не выполнялись.

## Реализовано

1. **Обнаружение GNU C++ toolchain.** Добавлен `compiler_toolchain`: ограниченный probe через `posix_spawn`, без shell. Используется compiler driver из активной CMake-конфигурации; фактические `cc1plus`, `as`, `collect2`, `ld` обнаруживаются и проверяются. Убрана зависимость от фиксированных путей GCC 13.
2. **Fail-closed регистрация Build/Test.** Handler `build_test.run` регистрируется только при доступном Landlock и успешно обнаруженном GNU toolchain. Без Landlock он остаётся отключённым; ослабленного fallback нет.
3. **Корректный статус sandbox-тестов.** Положительные тесты требуют Landlock и возвращают CTest skip-код 77 при его отсутствии. Отдельный тест проверяет fail-closed поведение.
4. **Карантин задач.** После исчерпания `max_attempts` задача переводится в терминальное `Quarantined`, сохраняется в `scheduler.sqlite`, не возвращается в очередь и сопровождается audit-событием `task.quarantined`. Числовые значения существующих состояний SQLite сохранены.
5. **Операторский просмотр карантина.** Добавлена команда `automindai-devagent quarantine` через IPC. Ответ ограничен 16 задачами и не содержит payload.
6. **Аудит workspace.** Улучшены сообщения об ошибках обхода workspace без ослабления проверок symlink и путей.
7. **Документация и manifest.** Обновлены README, архитектура, APSDS execution notes и корневой `FILE_MANIFEST.txt`.

## Проверки на сервере

| Проверка | Результат |
|---|---|
| Standalone CMake Release configure/build | PASS |
| Standalone CTest | 28 зарегистрировано: 26 PASS, 2 SKIP, 0 FAIL |
| Compiler toolchain discovery test | PASS |
| Отдельная проверка Landlock fail-closed | PASS |
| Корневая интегрированная сборка с `AUTOMINDAI_BUILD_DEVAGENT=ON` | PASS |
| CLI help / команда quarantine | PASS |
| Runtime health через IPC | PASS (`healthy=true`, 2 workers, 0 failures) |
| Намеренно ошибочная задача | Переведена в `Quarantined` после 3 попыток |
| Скрытие payload в quarantine response | PASS |
| Сохранение Quarantined после остановки и повторного запуска | PASS |
| Штатная остановка runtime | PASS |
| `tools/update_file_manifest.py --check` | PASS |
| `git diff --check` | PASS |

### Ограничение sandbox на текущем сервере

Текущий сервер использует Linux `5.10.134-18.0.16.lifsea8.x86_64`. Вызов `landlock_create_ruleset` возвращает `ENOSYS` (`Function not implemented`). Bubblewrap не установлен, unprivileged user namespaces заблокированы. Поэтому два положительных sandbox/build-test набора корректно отмечены как SKIP; реальное исполнение компилятора/тестового payload в изоляции на этом хосте не подтверждено. Build/Test handler отключается при старте runtime.

## Что ещё не реализовано

- Source patching / безопасное применение сгенерированных diff к изолированной копии.
- Полный LLM Gateway и вызов локальной Qwen-модели из DevAgent.
- Автономный цикл генерации patch → независимый QA → review artifact.
- Полный GitHub read-only adapter и controlled Draft PR adapter.
- Автоматическое распределение coding tasks между несколькими установками AutoMindAI.
- Положительные Landlock sandbox испытания на ядре с поддержкой Landlock.
- Windows Service и полноценные Windows runtime tests.
- 7–14-дневный staging/soak тест и production deployment.

## Следующие этапы

1. Подготовить Landlock-capable CI/runner и подтвердить позитивную sandbox ветку до включения изменяющих операций.
2. Разработать source-patch engine: только изолированная копия, allowlist путей, запрет protected boundaries, `git apply --check`, independent QA, артефакты только в review/rejected.
3. Подключить LLM Gateway через отдельный provider interface и локальный model backend, не давая модели прямого доступа к main.
4. Связать patch → build/test → independent verifier в APSDS/RuntimeService с durable checkpoints и idempotency.
5. Добавить read-only repository discovery и multi-agent coordination.
6. После платформенных и длительных тестов подготовить единый merge patch; main и production не изменять до прохождения gates.

**Вывод:** DevAgent Stage 1 hardening собран и проверен на сервере. Это не production-ready release и не завершённый автономный coding agent. Изменения сохранены в отдельной ветке и готовы к дальнейшей разработке и последующему объединению.
