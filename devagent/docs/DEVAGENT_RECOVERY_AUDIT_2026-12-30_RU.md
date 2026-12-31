# AutoMindAI DevAgent — локальный recovery-аудит и hardening

**Дата:** 2026-12-30
**Статус:** локально реализовано и проверено; серверное развёртывание не выполнялось.
**Исходная база:** `AutoMindAI-main.zip`, SHA-256 `891814b7bbabd9311ec4bf6f2818720631135562446000dcfa3178fcf03242cb`. Архив содержит экспорт исходников без `.git`, поэтому точный commit SHA исходной базы отсутствует.

## Результат

В текущую копию DevAgent внесены изменения в 24 файла (`20` изменённых и `4` новых, включая этот отчёт), только внутри `devagent/`. Дополнительно обновлён корневой `FILE_MANIFEST.txt`. Вне DevAgent не менялись исходные модули Android, Unreal, MHR, анатомия, мышцы/сухожилия, Skin Weights, DNA/RigLogic и facial rig.

### Реализованные изменения

1. **Обнаружение GNU C++ toolchain без жёстких путей GCC 13.** Добавлен `compiler_toolchain` — ограниченный probe через `posix_spawn`, без shell. Используется compiler driver из активной CMake-конфигурации; фактические пути `cc1plus`, `as`, `collect2`, `ld` обнаруживаются и проверяются. Build/Test handler регистрируется только при подтверждённом toolchain; при ошибке остаётся выключенным (fail-closed).
2. **Sandbox fail-closed.** Положительный запуск Build/Test разрешён только при доступном Landlock. При отсутствии ядровой функции агент не переходит на менее защищённый режим. Тест отдельно подтверждает отказ в таком окружении.
3. **Диагностика offline workspace audit.** Сообщения о сбоях перечисления/проверки путей содержат конкретную причину ОС и контекст пути, не ослабляя запрет на обход symlink и небезопасных файловых путей.
4. **Устойчивый карантин после исчерпания повторов.** Добавлено терминальное состояние `Quarantined` с сохранением прежних числовых значений enum. При исчерпании `max_attempts` запись сохраняется в `scheduler.sqlite`, исключается из повторной обработки и сопровождается audit-событием `task.quarantined`. Состояние восстанавливается после перезапуска. Для оператора добавлена команда `automindai-devagent quarantine` и запрос через IPC.
5. **Сокращение утечки данных.** IPC/CLI-список карантина показывает ID, число попыток и приоритет, но не выводит payload задачи.

## Проверки

| Проверка | Результат |
|---|---|
| Standalone DevAgent Release build | PASS |
| Строгие предупреждения C++ (`-Wall -Wextra -Wpedantic -Werror`) | PASS |
| CTest standalone | 28 тестов: 26 PASS, 2 SKIP, 0 FAIL |
| Fail-closed тест при недоступном Landlock | PASS |
| Обнаружение compiler toolchain | PASS |
| Корневая сборка AutoMindAI с `AUTOMINDAI_BUILD_DEVAGENT=ON` | PASS |
| CLI `--version` и наличие команды `quarantine` в `--help` | PASS |
| Read-only offline audit каталога DevAgent | PASS |
| Runtime health / IPC / bounded retry / quarantine E2E | PASS |
| Штатная остановка runtime после E2E | PASS |
| `FILE_MANIFEST.txt --check` после обновления | PASS |

Два пропуска — `automindai_restricted_process_executor_tests` и `automindai_build_test_engine_tests`. В текущем ядре контейнера `landlock_create_ruleset` возвращает `ENOSYS` (`Function not implemented`). Это не отмечено как успешная sandbox-проверка: позитивный изолированный запуск не был выполнен. Отдельная проверка доказывает, что в таком случае Build/Test блокируется, а не запускается без изоляции.

### Runtime E2E

На отдельном временном каталоге запущен собранный интегрированный бинарник. Проверены `healthy=true`, приём задачи с намеренно некорректными данными, три ограниченные попытки, состояние `Quarantined`, выдача задачи через IPC-команду `quarantine`, отсутствие payload в ответе и штатное завершение процесса. Тестовые SQLite и логи находятся вне репозитория и не включены в исходный пакет.

## Ограничения и незакрытые этапы

- Это **не подтверждение 24/7 production-ready**. Целевой 7–14-дневный soak-тест не выполнялся.
- Новый сервер существует, но на момент этой локальной работы удалённые вызовы Desktop Commander и GitHub API были исчерпаны. Изменения не отправлялись на сервер и в GitHub; push, PR, merge и deployment не выполнялись.
- Положительная ветка Landlock sandbox не проверена на целевом сервере. Нужен повторный запуск тестов на ядре с Landlock; без этого Build/Test должен оставаться заблокированным.
- Bubblewrap и полноценные user/mount/PID/network namespaces не подтверждены. Landlock/seccomp в текущей реализации не равнозначны полноценной VM-изоляции недоверенного кода.
- В текущем DevAgent нет полного производственного LLM Gateway, RAG/общей памяти, готового GitHub PR adapter и автономного end-to-end цикла генерации патча → независимого QA → Draft PR. Не заявлять, что агент сам пишет и сливает произвольный код.
- Наличие APSDS approval/risk-контракта не заменяет фактическое двойное ревью L3 и branch protection на удалённом репозитории.
- Конфигурация Windows/Named Pipe присутствует в исходниках, но в этой среде Windows-сборка и runtime не проверялись.

## Безопасный порядок переноса на новый сервер

1. Получить актуальный checkout/архив на сервере и сохранить серверную резервную копию. Не заменять весь существующий worktree архивом вслепую.
2. Сравнить изменения с текущей серверной веткой; экспорт исходников не содержит Git history, поэтому нельзя считать его эквивалентом ветки или commit.
3. Применить patch только после сравнения базовых файлов и разрешения конфликтов с сохранением серверных изменений.
4. Выполнить Release configure/build и полный CTest на целевом хосте. Отдельно проверить наличие Landlock и пройти позитивные sandbox-тесты; при `ENOSYS` не включать Build/Test handler.
5. Провести staging/soak, проверку прав пользователя службы, socket ACL, лимитов CPU/RAM и восстановления SQLite из backup. Только после этого готовить systemd deployment с отдельным rollback.
6. Production merge/deploy, GitHub push/PR/merge и L2/L3 изменения выполнять только после необходимых ревью/разрешений.

## Команды локальной сборки

```bash
cmake -S devagent -B build-devagent \
  -DCMAKE_BUILD_TYPE=Release -DAUTOMINDAI_BUILD_TESTS=ON
cmake --build build-devagent --parallel 2
ctest --test-dir build-devagent --output-on-failure --parallel 1

cmake -S . -B build-integrated \
  -DAUTOMINDAI_BUILD_DEVAGENT=ON \
  -DBUILD_TESTING=OFF \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-integrated --target automindai-devagent --parallel 2
```

Состояние после этой работы: **локальная DevAgent recovery-сборка проверена; перенос на сервер и production-развёртывание ожидают восстановления удалённого доступа и проверки целевого окружения.**
