> **АКТУАЛЬНО НА 2027-01-01, после merge `14fc6acb8d0d81035e6977b4bf90459c94d1f038`.** Этот файл сохранён как исторический handoff. Разделы ниже отражают состояние на момент первоначальной подготовки и содержат уже устаревшие статусы публикации Stage 2/Stage 4, PR и доступности сервера. Для текущего состояния см. `docs/DEVAGENT_STAGE2_STAGE3_STAGE4_INTEGRATION_2027-01-01_RU.md` и обновление в конце этого файла. Не использовать старые SHA/статусы как актуальную основу для изменений.

# AutoMindAI DevAgent — восстановление состояния разработки из памяти

**Дата:** 2027-01-01  
**Назначение:** передача точного состояния DevAgent в новый чат и сохранение незавершённых изменений, которые ещё не попали в GitHub.  
**Важно:** этот документ — handoff/инвентаризация, а не утверждение, что исходники Stage 2/Stage 4 уже опубликованы или прошли финальную проверку.

## 1. GitHub: актуальная база и параллельные изменения

Основной репозиторий: https://github.com/denisa141-wq/AutoMindAI  
Отдельный репозиторий DevAgent: https://github.com/denisa141-wq/AutoMindAI-DevAgent

На момент создания этого документа:
- `main` AutoMindAI: `850a664a9d773caaeef1b3ddb297d9ef27299e37`.
- Эта ветка handoff создана от указанного SHA; `main` не изменяется и не переписывается.
- PR #519: `integration/local-main-final-report-20270101` → `main`; head `92ae8152b7e1a646a3ac3db146edb6b1f5af71c0`; один файл отчёта `docs/FINAL_LOCAL_MAIN_MERGE_2027-01-01_RU.md`; на момент проверки PR открыт и GitHub сообщил `mergeable=true`.
- PR #517: `fix/windows-apsds-transport-and-mhr-storage-audit-20270101` → `main`; head `554b979c07d0e3dd92781f3c021133b6d2a0252e`; меняет `.github/workflows/persist-mhr-source-assets.yml` и `tests/apsds_job_bridge_tests.cpp`; на момент проверки открыт и GitHub сообщил `mergeable=false`. Его изменения являются параллельной работой и должны быть сохранены; не закрывать, не перезаписывать и не сливать принудительно.
- Предыдущая проверка PR #517 показывала старую базу `5ff11ca`, поэтому сначала требуется обновить его сравнение с актуальным `main`, а не предполагать, что конфликт уже устранён.

Stage 1 DevAgent уже вошёл в основную историю AutoMindAI отдельным merge-коммитом. В истории есть merge `a6fd803` от ветки `work/devagent-autonomous-coding-20270101`; в актуальном `main` присутствуют базовые исходники DevAgent, включая restricted process executor, Build/Test Engine, Bubblewrap executor, runtime и тесты. Подробный существующий отчёт: `devagent/docs/DEVAGENT_RECOVERY_AUDIT_2026-12-30_RU.md`.

## 2. Stage 1 — уже опубликованная база

В `main` сохранена базовая hardening-реализация:
- обнаружение активного GNU C++ toolchain без жёсткой привязки к GCC 13;
- fail-closed регистрация Build/Test при отсутствии Landlock;
- отсутствие менее защищённого fallback при недоступном Landlock;
- durable quarantine для задач после исчерпания retry;
- просмотр карантина через IPC без вывода task payload;
- диагностика workspace audit;
- обновлённая документация и manifest.

Зафиксированные в Stage 1 отчёте проверки: standalone Release configure/build PASS; 28 CTest, из них 26 PASS, 2 SKIP, 0 FAIL; интегрированная сборка PASS; runtime quarantine E2E PASS; manifest и `git diff --check` PASS.

**Ограничение Stage 1:** на проверявшемся Linux 5.10 `landlock_create_ruleset` возвращал `ENOSYS`; Bubblewrap и unprivileged user namespaces были недоступны. Два позитивных sandbox-теста корректно пропускались. Это не доказывает успешное исполнение недоверенного кода в sandbox. Build/Test должен оставаться заблокированным, если требуемый backend недоступен.

## 3. Stage 2 — pipeline локальной модели и проверяемых patch proposals

### Рабочая копия и статус

Stage 2 разрабатывался в отдельной worktree:
- `/home/admin/worktrees/devagent-autonomous-coding`
- ветка разработки: `work/devagent-autonomous-coding-20270101`
- на момент последней сохранённой проверки эти дополнительные файлы Stage 2 оставались незакоммиченными в этой worktree и не были подтверждены как присутствующие в GitHub `main`.

Не путать уже слитую в main основу Stage 1 с незавершёнными локальными исходниками Stage 2.

### Файлы Stage 2

Добавлялись:
- `devagent/include/automindai/code_proposal_engine.hpp`
- `devagent/src/code_proposal_engine.cpp`
- `devagent/include/automindai/git_patch_verifier.hpp`
- `devagent/src/git_patch_verifier.cpp`
- `devagent/include/automindai/unified_diff_generator.hpp`
- `devagent/src/unified_diff_generator.cpp`
- `devagent/include/automindai/local_model_http_transport.hpp`
- `devagent/src/local_model_http_transport.cpp`
- тесты: `code_proposal_engine_tests.cpp`, `git_patch_verifier_tests.cpp`, `unified_diff_generator_tests.cpp`, `local_model_http_transport_tests.cpp`
- скрипты: `devagent/tools/run-local-model.sh`, `devagent/tools/run-with-local-model.sh`
- документация: `docs/DEVAGENT_CODE_PROPOSAL_PIPELINE_RU.md`, дополнения README и architecture.

### Реализованное поведение по сохранённому техническому описанию

- `CodeProposalEngine` читает только файлы, явно перечисленные в manifest, из `AdaptiveWorkspace::in_progress_directory()` (каталог под `self-development/sandbox/in-progress`).
- Ограничения входа: до 8 файлов, 4 KiB на файл, 8 KiB совокупного контекста; ограниченный размер patch, лимит генерации до 1024 output tokens с динамическим масштабированием.
- Запрещены protected paths: automotive safety/ECU/OBD/ADAS/brakes/steering, anatomy/avatar rig/skin weights/RigLogic/DNA, security, `device_gateway`, `third_party`, credentials/secrets; дополнительно блокируются symlink, binary files, generated directories и secret markers.
- Ответ модели считается недоверенным. Разрешены только пути из allow-list и формат полного содержимого перечисленных файлов; некорректный результат отклоняется. Предусмотрена одна ограниченная повторная генерация.
- `UnifiedDiffGenerator` использует доверенный `/usr/bin/diff` через `posix_spawn`, без shell; временные каталоги/файлы имеют ограниченные права; проверяется source snapshot.
- `GitPatchVerifier` выполняет только `/usr/bin/git apply --check --whitespace=error` через `posix_spawn`, с очищенным окружением, timeout и ограниченной диагностикой. Он не применяет patch.
- Принятый кандидат сохраняется только в review-area с метаданными `patch_validation=git_apply_check_passed`, `patch_applied=false`, `commands_executed=false`. Ошибочные кандидаты отклоняются. Повторный запуск проверяет manifest и исходный snapshot заново.
- В корневом CMake добавлялась опция `AUTOMINDAI_DEVAGENT_ENABLE_LOCAL_LLM` (по умолчанию OFF, Linux-only); используется существующий `OpenAICompatibleProvider` и libcurl; локальный endpoint ограничен loopback.
- Этот pipeline не даёт модели прямого доступа к main, shell, произвольным командам или операциям применения patch.

### Локальная модель и секреты

- Использовалась Qwen2.5-Coder-7B-Instruct-GGUF Q4_K_M; модельный файл хранится вне Git, размер около 4.68 GB.
- Информация о точном hash хранится в локальном `/home/admin/models/AutoMindAI/MODEL_INFO_7B.md`; hash нельзя угадывать и нельзя коммитить модель/ключи в репозиторий.
- API key был внешним файлом с ограниченными правами `/home/admin/models/AutoMindAI/model-api-key`; его содержимое не включать в Git, логи или handoff.
- llama-server использовал loopback `127.0.0.1:11435`, без web UI, context 8192.
- Qwen 1.5B fallback: raw inference OK, malformed patch rejected.
- Для Qwen 7B ранее был успешен E2E с full-file replacement → diff → git apply check. Более поздний E2E после дополнительного hardening был прерван потерей Termalin-связи; его статус не подтверждён.

### Проверки Stage 2

Зафиксированный результат standalone DevAgent: 31 тест, 29 PASS, 2 SKIP, 0 FAIL. Два SKIP относились к отсутствию Landlock. Корневая интегрированная сборка с local LLM enabled проходила; тест local transport проходил. Это результаты прошлой локальной worktree, не актуальная CI-проверка GitHub и не основание объявлять Stage 2 уже слитым.

## 4. Stage 4 — изолированный chroot + seccomp fallback

### Изолированная worktree и build

Stage 4 находился в отдельной экспериментальной worktree:
- исходники: `/mnt/workspace/AutoMindAI-sandbox/devagent-chroot-sandbox-work`
- build directory: `/mnt/workspace/builds/AutoMindAI-stage4-devagent-build-20270101`
- подготовка toolchain планировалась в `/mnt/workspace/AutoMindAI-sandbox/toolchains/gcc11-chroot`.

Эти пути относятся к недоступной серверной файловой системе. Наличие файлов и актуальный Git status после восстановления связи нужно подтвердить заново.

### Затронутые исходники

По сохранённому журналу в Stage 4 изменялись:
- `devagent/src/restricted_process_executor.cpp`
- `devagent/include/automindai/restricted_process_executor.hpp`
- `devagent/src/build_test_engine.cpp`
- `devagent/src/main.cpp`
- `devagent/tools/prepare-chroot-toolchain.py`
- `devagent/tests/build_test_engine_tests.cpp`.

### Реализация по сохранённому описанию

- Добавлен backend chroot для случая, когда Landlock ABI недоступен, но имеется проверенный подготовленный root filesystem/toolchain.
- Корень sandbox/toolchain должен быть root-owned, приватным, без symlink/special files и с проверяемым manifest; uid/gid sandbox должны быть отдельными непривилегированными значениями, не занятыми существующими процессами.
- Проверяется ELF interpreter и его сопоставление внутри chroot; после входа сбрасываются supplementary groups, GID и UID.
- Seccomp ограничивает сеть, namespace creation, mount/chroot, смену uid/gid/capabilities и ряд опасных syscall. Разрешение fork/exec зависит от фазы: build phase допускает необходимые subprocess, test phase запрещает создание процессов.
- Toolchain проверяется на GCC 11 x86_64 layout и набор обязательных файлов; run-time workspace создаётся отдельно, toolchain клонируется hardlink/copy из immutable root; workspace копируется и передаётся sandbox uid; тестовый бинарник запускается в chroot.
- Build/Test Engine выбирает Landlock, если ABI доступен и toolchain настроен; иначе chroot backend только при наличии прошедшего проверку toolchain. Если ни один backend не доступен, поведение остаётся fail-closed.
- Добавлена переменная `workspace_measurement_root` для совокупного контроля размеров workspace.
- Добавлялись env настройки `AUTOMINDAI_DEVAGENT_CHROOT_TOOLCHAIN_ROOT`, `AUTOMINDAI_DEVAGENT_CHROOT_SCRATCH`, `AUTOMINDAI_DEVAGENT_SANDBOX_UID`, `AUTOMINDAI_DEVAGENT_SANDBOX_GID`.
- Тест chroot должен проверять uid/gid, deny для network/chroot/setuid/setgid/mount/unshare/fork, отсутствие host /proc и SSH видимости, read-only /etc/passwd и доступ на запись только в workspace.

**Эта реализация экспериментальная и не должна включаться в production до независимой проверки chroot/seccomp.** Chroot сам по себе не является эквивалентом VM/контейнера; обязательны тесты обхода границы и rootless-проверки.

### Статус проверки Stage 4

- Отдельная компиляция `restricted_process_executor.cpp` с `-std=c++20 -Wall -Wextra -Wpedantic -Werror` ранее проходила до последних изменений; после последних правок требуется повторить.
- `build_test_engine.cpp` не был подтверждён как успешно собранный после последнего изменения структуры.
- Последний зафиксированный CTest: 29 тестов, 27 PASS, 2 SKIP, 0 FAIL. Оба sandbox набора были пропущены из-за отсутствия Landlock и неподготовленного chroot toolchain. Этот результат не является позитивным E2E chroot тестом.
- Подготовка GCC 11 chroot toolchain зависла на копировании большого `/usr/include`; job ID `jz11vu630h`, наблюдавшийся PID `164142`. Последний статус процесса был ожидание I/O. Не оставлять задачу без проверки; сначала проверить job/process и безопасно остановить или переработать копирование.
- Также в сохранённом состоянии фигурировали build jobs `u1an9aswqd`, `3mwp8wcs3w`, CTest job `162qb4gai0`. Их статусы нужно запросить у Termalin, не предполагать завершение.
- Потенциальные места обязательного review: seccomp BPF jump offsets для clone/clone3; ELF interpreter path traversal/null-termination; проверка ownership/immutability toolchain; race при выборе sandbox UID/GID; суммарные disk quotas; копирование test artifact до очистки chroot; защита scratch root; фактическое отсутствие host proc/secret visibility.

## 5. Последнее известное состояние Termalin

Последняя проверка списка серверов показала зарегистрированный Linux-host как **offline**; последнее подключение указано `2027-01-01T03:20:00Z`. Поэтому рабочие каталоги и незакоммиченные Stage 2/Stage 4 изменения не были доступны для извлечения в этой сессии.

На сервере Ubuntu для запуска агента подключения использовалась команда:
```bash
sudo systemctl start termalin-agent
```
После запуска нужно повторно проверить host status, а не предполагать, что канал восстановлен.

## 6. Обязательный порядок продолжения после восстановления доступа

1. Считать новый актуальный `main` SHA; не использовать старые SHAs из предыдущих сессий без проверки.
2. Проверить `git status --short --branch`, `git worktree list`, `git log`, локальные branches и все активные jobs во всех перечисленных worktrees.
3. Сохранить резервную копию рабочих деревьев и Git bundle до любых rebase/reset/clean; не выполнять destructive cleanup и не трогать незакоммиченные изменения других агентов.
4. Проверить завершение/остановку зависшего toolchain preparation job; сохранить промежуточные логи перед любым cleanup.
5. Сравнить Stage 2 и Stage 4 с актуальным `main` и PR #517/#519; совместимые изменения интегрировать, конфликты разрешать без потери чужого функционала.
6. Повторить строгую компиляцию с `-Wall -Wextra -Wpedantic -Werror`, полную CMake Release build, CTest, manifest check и `git diff --check`.
7. Отдельно выполнить позитивный chroot/seccomp E2E на подготовленном toolchain и проверять, что при нарушении границ процесс блокируется. Пока этого нет, backend не объявлять пригодным.
8. Повторить Qwen2.5-Coder 7B E2E после последнего hardening: prompt → proposal → unified diff → `git apply --check` → review artifact; удостовериться, что исходный workspace не меняется.
9. Проверить интеграцию на актуальной базе и только затем сделать один консолидированный commit/patch и отдельный PR. Не force-push, не обновлять main путём перезаписи.
10. Зафиксировать результаты и SHA-256 артефактов в отчёте и обновить `FILE_MANIFEST.txt`.

## 7. Что нельзя заявлять на основании текущего handoff

- Stage 2 и Stage 4 не опубликованы как проверенные исходники в `main`.
- Последний Stage 4 chroot fallback не прошёл позитивный end-to-end sandbox тест.
- Два CTest SKIP не считать PASS.
- Не объявлять DevAgent автономным production coding agent: требуется завершить patch proposal → independent QA → review/PR lifecycle и длительную проверку.
- Не утверждать, что GitHub main уже получил все локальные исправления: этот документ переносит состояние и план, но не восстанавливает недоступные локальные исходники.
- Не добавлять API keys, model credentials, модельные файлы или содержимое secret-файлов в репозиторий.

**Точное резюме:** Stage 1 уже опубликован; Stage 2 и Stage 4 восстановлены здесь как техническая инвентаризация из сохранённой памяти. Для фактического переноса их исходного кода необходимо восстановить Termalin-доступ к рабочим деревьям, сравнить их с текущим main и подтвердить сборку/тесты.


---

## Актуализация GitHub — 2027-01-01, 12:40 UTC

### Текущая основа

- Основной репозиторий: `denisa141-wq/AutoMindAI`.
- Текущий `main` при записи: `14fc6acb8d0d81035e6977b4bf90459c94d1f038`.
- Последние интеграционные PR: #529 (embedded DevAgent Stage 2/3 и opt-in Stage 4), #532 (workflow/dependencies), #534 (lifetime fix для BuildTestEngine), #535 (MHR read-only audit), #536 (интеграционный аудит и release gates).
- PR #531 закрыт как superseded: proposal/candidate engines и тесты уже находились в основном `main`; старая ветка могла вернуть доинтеграционные `main.cpp`, CMake и CI.
- PR #513 закрыт как superseded после проверки 13 файлов: Qwen3 pin, SHA-256, prompt escaping, model rollback, JNI API corrections, cross-platform APSDS assertions и Qt test source registration уже присутствуют в текущем `main`. Старую ветку не сливать повторно.

### Фактическое состояние Stage 2/3 в embedded DevAgent

- Stage 2 (ограниченная local-model proposal generation, manifest allow-list, patch generation, `git apply --check`, review-only artifacts) интегрирован в `AutoMindAI/devagent`.
- Stage 3 (clean Git snapshot, isolated candidate, проверка и отдельный Build/Test) интегрирован.
- Local LLM опция по умолчанию OFF; локальный transport ограничен loopback, ответы модели не применяются к исходному checkout автоматически.
- Не путать embedded DevAgent в основном приложении и самостоятельный репозиторий `AutoMindAI-DevAgent`.

### Stage 4 и граница привилегий

- Опциональный GCC 11 chroot+seccomp backend интегрирован и проходит hosted root-run E2E в CI.
- Это подтверждает тестовый привилегированный backend, но не запуск из обычного systemd unit (`User=automindai`, `NoNewPrivileges=true`).
- Для production fallback всё ещё нужен отдельный ограниченный root-owned helper/service с аутентифицированным IPC, фиксированной схемой команд и собственными лимитами.
- Не выдавать долгоживущему DevAgent `CAP_SETUID`/`CAP_SETGID`; не менять пользователя systemd-сервиса ради обхода этого gate.

### Standalone DevAgent

- Репозиторий: `denisa141-wq/AutoMindAI-DevAgent`.
- Проверенный main на момент аудита: `c12e6078378636fe486f8f95a189b082f3688fca`; C++ CI run `53131679017` прошёл.
- Самостоятельный репозиторий пока не имеет parity с embedded Stage 2/3/4. В нём отсутствуют proposal/candidate engines и local-model transport, а Build/Test Engine требует Landlock и не содержит текущего GCC 11 chroot backend.
- Слепая замена standalone дерева на embedded `devagent/` запрещена: различаются RuntimeControl, Scheduler, RuntimeSupervisor, executor интерфейсы и тесты. Переносить только согласованные модули после API/ownership audit.

### Qwen3 Android — текущий runtime gate

- В основном `main` уже находятся Qwen3 0.6B GGUF pinned revision, точные size/SHA-256, фоновая полная проверка файла, atomic install/rollback и legacy Qwen2.5 fallback.
- `QwenChatPrompt` разрывает пользовательские специальные токены; JNI очищает пользовательские ChatML marker spellings и строит ограниченный одноходовый prompt.
- Текущая JNI реализация использует ручной ChatML subset; она не подтверждает поддержку произвольного Jinja template из GGUF. Требуются проверка шаблона на фактической модели и физическом Android-устройстве, плюс измерения RAM/температуры/скорости.
- До закрытия runtime gate не объявлять Qwen3 migration полностью проверенной и не удалять legacy Qwen2.5.

### Исправления и контроль слияний

- PR #534 исправил use-after-scope: обработчики удерживают `BuildTestEngine` через shared ownership, а не захватывают локальный объект по ссылке.
- PR #535 добавил read-only audit семи официальных MHR FBX Git blobs и SHA-256 manifest; workflow не скачивает, не коммитит и не пушит файлы.
- PR #536 добавил этот аудит и оставшиеся release gates в консолидированный Stage 2–4 отчёт.
- Открытые или старые PR нельзя сливать без проверки их base/head SHA, полного diff и current-head CI. Устаревшие ветки сохранять, если их полезная информация уже перенесена.

**Итог:** основной AutoMindAI содержит embedded Stage 2/3 и тестовый opt-in Stage 4; standalone DevAgent ещё требует feature parity; production systemd chroot helper и физическая проверка Qwen3 остаются release gates. Этот handoff сохраняется для истории и не заменяет актуальные исходники/CI.
