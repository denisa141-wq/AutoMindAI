# Интеграция AutoMindAI ↔ DevAgent

## Реализовано

- AutoMindAI содержит локальные `PlanningEngine`, `BackgroundJobStore`, `BackgroundJobService` и `apsds::JobBridge`. Локальное обслуживание семантического индекса использует доверенный обработчик и независимую QA-проверку.
- Добавлен Qt-клиент DevAgent. Он запускает только явно настроенный executable через `QProcess` с массивом аргументов; shell не используется. Доступны запрос статуса, список APSDS-целей, отправка инженерной цели и авторизация шага. Отправляемая цель принудительно получает `requires-approval=1`.
- В чате добавлена панель DevAgent с действиями проверки состояния и просмотра целей.
- Добавлен отдельный C++ `DevAgentApsdsClient` для Runtime Control v1: AF_UNIX, проверки socket/peer, строгий Goals parser, типизированные результаты и запрет автоматического повтора SubmitGoal. `JobBridge` получил явное делегирование только `engineering/workspace-audit`, отдельную авторизацию после повторного чтения remote Goals и ручную reconciliation-функцию. После неопределённого submit совпадение ID/title/domain/step не подтверждает идентичность заявки, поскольку v1 не возвращает evidence/priority/risk. Удалённая операция не меняет локальный planner journal.
- Добавлен `devagent_apsds_client_tests` для корректного и повреждённого Goals wire-format; в `apsds_job_bridge_tests` добавлены проверки отклонения неразрешённой двухшаговой задачи и неверного шага авторизации. Эти тесты добавлены в CMake, но пока не запускались.
- В DevAgent добавлен типизированный APSDS executor: allow-list обработчиков по паре domain/step, отдельный QA verifier, контроль порядка шагов и статуса цели, отмена/пауза, ограниченные повторы и блокировка цели после исчерпания попыток.
- Встроенный обработчик `engineering/workspace-audit` выполняет read-only инвентаризацию workspace и проверяет сформированный отчёт независимо.

## Проверки на удалённом Linux-сервере

- Базовые проверки до добавления прямого IPC-клиента: AutoMindAI Core `cmake --build build-audit -j1` и CTest **100/100 passed**; DevAgent `cmake --build build -j1` и CTest **24/24 passed**. Эти результаты относятся к предыдущему состоянию исходников и не подтверждают текущие изменения.
- `git diff --check` ранее проходил для обоих репозиториев до текущего IPC-инкремента; после новых правок не запускался.
- Текущий IPC-клиент, изменения JobBridge, CMake и новые тесты пока не скомпилированы и не запускались. Необходимые Qt6 development packages по-прежнему отсутствуют.
- `systemd-analyze verify deploy/systemd/automindai-devagent.service` — успешно.
- DevAgent E2E через локальный Unix socket: `status`, `goals`, submit `engineering/workspace-audit`, выполнение и независимая QA-проверка — цель завершена со статусом `completed`; runtime `healthy=true`, `worker_failures=0`.
- AutoMindAI Core запущен на сервере и прошёл startup/shutdown smoke test; текущий экземпляр запущен в фоне.
- Конфигурация AutoMindAI с путём к локальному DevAgent и socket прошла `--check-config`.

## Текущее состояние запуска

- AutoMindAI Core запущен как пользовательский процесс `ubuntu` с конфигурацией `/home/ubuntu/.local/state/automindai-app/server.ini`.
- Новый DevAgent запущен отдельным пользовательским процессом `ubuntu`; socket имеет права `0600` и находится в приватном каталоге `/home/ubuntu/.local/state/automindai-devagent-integration/data/control.sock`.
- Системная служба `/usr/local/bin/automindai-devagent` остаётся старой версией и не заменялась. Новый процесс не подменял системную службу и использует отдельное хранилище/endpoint.

## Ограничения и незавершённая интеграция

- Qt6 development packages и `qmllint` на сервере отсутствуют. Поэтому Qt-клиент и QML-панель не скомпилированы и не проверены в runtime; GUI не запущен.
- Текущий `apsds::JobBridge` AutoMindAI пока выполняет локальные задачи через `BackgroundJobService`; он ещё не делегирует задания непосредственно DevAgent по IPC. Qt-клиент и APSDS executor DevAgent уже обмениваются командами через CLI/Unix socket, но это отдельный управляющий путь.
- Для полноценной связи JobBridge ↔ DevAgent требуется отдельный C++ IPC adapter, синхронизация состояний локальных/удалённых целей и тесты повторной доставки/идемпотентности.
- Подготовлена спецификация будущего IPC-адаптера: `docs/DEVAGENT_IPC_ADAPTER_DESIGN_RU.md`. В ней зафиксированы wire-формат v1, проверки безопасности, неопределённый результат submit после timeout, ограничения reconciliation и обязательные тесты. Это проектирование, не реализация.
- В аудите обнаружена неоднозначность ответа Goals v1: title/domain/step id не экранируются от `|` и переводов строки. Клиент обязан отвергать такие ответы; для полноценного исправления нужен versioned wire-format v2.
- Углублён аудит реализации DevAgent Runtime Control v1 выявил неоднозначность `|`/LF в title и step id, а также молчаливое усечение ответов свыше 8192 байт. В `AutoMindAI-DevAgent/src/runtime_control.cpp` внесены локальные исправления: response-safe hex decode теперь отклоняет `|` и LF в title/step id; Linux и Windows server paths вместо усечения возвращают явный `ResponseCode::Error` с коротким сообщением. В `tests/runtime_control_tests.cpp` добавлены отрицательные кейсы для `|` и LF. Резервные копии исходника и теста сохранены в `/home/ubuntu/automindai-backups/` с суффиксом `pre-ipc-hardening-20261226`.
- Исследована готовая транспортная библиотека Boost.Asio по официальной документации. На машине нет заголовков Boost.Asio/standalone Asio, а AutoMindAI не объявляет Boost dependency. Поэтому не добавлялась непроверенная обязательная зависимость: текущий POSIX транспорт оставлен до установки библиотеки и отдельной миграции. Boost.Asio сам по себе не заменяет проверки peer credentials; их нужно оставить через native handle.
- Новая версия DevAgent не установлена в systemd. Для замены системной службы нужны привилегии администратора; действующая старая служба оставлена без изменений.
- Дополнительно исправлена неопределённость результата в Qt-клиенте AutoMindAI: timeout или превышение 64 KiB во время `goal-submit` теперь возвращает явный статус `INDETERMINATE` с запретом автоматического повтора и инструкцией запросить Goals для ручной сверки. Это предотвращает ошибочную трактовку потенциально сохранённой цели как обычного отказа. Резервная копия `devagent_control_client.cpp.pre-submit-timeout-fix-20261226` сохранена. Изменение пока не прошло компиляцию/Qt runtime-тест, поскольку Qt6 development packages на сервере отсутствуют.
- Unreal Engine 5.6 Editor Runtime, физическое оборудование, Faster-Whisper, Qwen3-TTS и реальные модели LLM на этом сервере не проверялись.

## Безопасность

- DevAgent принимает только зарегистрированные типизированные обработчики; произвольное выполнение shell-команд не добавлялось.
- Удалённая цель, отправляемая из Qt-клиента, требует отдельной авторизации шага.
- Системная служба и её данные не изменялись. Рабочие деревья AutoMindAI и DevAgent сохранены; резервные патчи и архивы находятся в `/home/ubuntu/automindai-backups/`.

## Подключение прямого IPC к настольному интерфейсу — следующий инкремент

В `ChatController` добавлен отдельный `DevAgentApsdsClient`, отдельный
локальный APSDS planner с журналом `devagent-apsds-goals.state` и отдельный
`JobBridge`. Журнал DevAgent не смешивается с журналом локального
Self-Evolution индекса. Bridge не регистрируется как локальный исполнитель:
удалённые задачи не исполняются локальным BackgroundJobService.

В QML-панели добавлены действия:
- «Проверить» — Runtime Control Status;
- «Цели» — строгий разбор списка удалённых целей;
- «Аудит» — отправка ограниченной заявки `engineering/workspace-audit`;
- «Сверить» — ручная reconciliation по Goal ID;
- «Одобрить» — отдельная авторизация только шага `workspace-audit`.

Настройки:
- `devagent.apsds_enabled=false` — безопасное значение по умолчанию;
- `devagent.apsds_socket` или переменная окружения
  `AUTOMINDAI_DEVAGENT_CONTROL_SOCKET` задаёт путь к доверенному локальному
  Unix socket. При отсутствии отдельного пути используется
  `devagent.control_socket`.
- Для включения прямого клиента необходимо явно установить
  `devagent.apsds_enabled=true` и задать путь к socket.

На первом этапе вызовы панели были синхронными. Это состояние заменено
инкрементом от 2026-12-26 ниже: прямые APSDS операции выполняются в выделенном
worker thread, а UI получает результаты через queued invoke.

Текущая интеграция не компилировалась и не запускалась после правок. QML
runtime, реальное соединение с DevAgent, авторизация и полный E2E остаются
непроверенными. Не отправлять в GitHub до сборки, CTest, QML lint и IPC E2E.

## Перенос прямого APSDS IPC в worker thread — 2026-12-26

Все операции прямого клиента из UI теперь запускаются через выделенный
`QThread::create` worker:
- Status;
- Goals и строгий разбор ответа;
- submit allow-listed workspace audit;
- ручная reconciliation;
- отдельная авторизация шага.

Worker выполняет сетевой вызов и работу с выделенными APSDS planner/bridge.
Результат возвращается в UI через queued `QMetaObject::invokeMethod`.
Добавлено отдельное состояние `devAgentApsdsBusy_`; QML блокирует повторные
действия на время операции. Legacy `DevAgentControlClient` остаётся отдельным
механизмом и не подменяется новым транспортом.

В деструкторе контроллера worker ожидается до остановки фонового сервиса и
уничтожения planner/bridge/store, так как worker использует эти объекты.
Операции сериализованы: одновременно допускается только один APSDS worker.
Сетевой timeout клиента ограничивает ожидание; `requestInterruption` сам по
себе не отменяет блокирующий системный вызов, поэтому shutdown может ожидать
окончания transport deadline.

Статус проверки этого инкремента:
- статически просмотрены жизненный цикл контроллера, QThread-паттерн и
  маршруты Status/Goals/submit/reconcile/authorize;
- C++ compilation и CTest не запускались;
- QML lint/runtime не запускались;
- реальный IPC E2E не запускался;
- GitHub не затрагивался.

Дополнительно расширен `devagent_apsds_client_tests`: добавлен Linux-only
локальный AF_UNIX fake server. Контрактная проверка создаёт приватный каталог
0700 и socket 0600, проверяет peer UID через реальный локальный сокет,
проверяет request header (magic, version, command и длины полей), ID/domain
для Authorize, полный hex-encoded payload для Submit, возвращает response
header/body и проверяет Status, Goals, Authorize и Submit round-trip. Серверный accept
ограничен poll deadline, чтобы ошибка клиента не оставляла тест зависшим.
Проверки добавлены в существующий CTest target; CMake link dependency
`Threads::Threads` уже публично экспортируется через `automind_core`.

Ни один тест не запускался после добавления fake server. Контрактные тесты
считаются написанными, но не пройденными до фактического запуска.

## Отрицательные сценарии AF_UNIX fake-server — 2026-12-26

В `tests/devagent_apsds_client_tests.cpp` добавлен Linux-only helper
`verify_response_failure`, который поднимает изолированный AF_UNIX fake-server
в каталоге 0700 с socket 0600. Дополнительно к успешным round-trip проверкам
теперь описаны сценарии:

- Runtime Control `Rejected` (code 1) с проверкой сообщения;
- Runtime Control `Error` (code 2);
- неизвестный response code;
- неверный Magic и Version;
- усечённый response header;
- усечённое response body;
- объявленный размер ответа 8193 байта при лимите 8192;
- отсутствие ответа до истечения клиентского deadline (5 секунд).

Тестовый сервер принимает только одно соединение, ограничивает ожидание
accept через `poll`, закрывает peer и удаляет временный socket/каталог после
завершения сценария. Для timeout-сценария сервер удерживает соединение 5.5
секунды, чтобы проверить клиентский deadline.

Проверки зарегистрированы в уже существующем CMake target
`devagent_apsds_client_tests`; новый target и зависимости не добавлялись.
Резервные копии теста и этого документа сохранены в
`/home/ubuntu/automindai-backups/` до изменений.

**Статус:** тестовые сценарии добавлены в исходник, но компиляция и запуск
не выполнялись. Поэтому они не считаются пройденными. Статический просмотр
не заменяет проверку компилятором и CTest. GitHub не изменялся.

Дополнительно при разборе Runtime Control response выявлен важный случай
неопределённого результата: серверный `ResponseCode::Error` может быть
сформирован уже после выполнения обработчика, например если сформированное
сообщение превышает лимит ответа. Для команды Submit это не является
доказательством отсутствия сохранённой цели. Поэтому клиент теперь отображает
code 2 как `Indeterminate` для Submit и как `TransportError` для read-only/
authorization команд. Code 1 остаётся явным `Rejected`. В fake-server тест
добавлены проверки Error и timeout именно через Submit, ожидающие
`Indeterminate`. Это изменение не запускалось и пока подтверждено только
статическим просмотром.

Статический аудит shutdown выявил дополнительный риск владения: объект
`QThread` имеет affinity GUI-потока, а его `finished -> deleteLater` может
оставить deferred-delete событие в очереди, пока деструктор контроллера
блокирует GUI-поток вызовом `wait()`. После гарантированного join деструктор
теперь явно удаляет завершённый объект QThread и очищает QPointer. Worker
по-прежнему завершается до уничтожения planner/bridge/store. Резервная копия
`chat_controller.cpp.pre-qthread-cleanup-fix` создана до изменения.
Изменение требует компиляции и Qt runtime-проверки; пока это статическая
корректировка, не подтверждённая выполнением.

## Согласование APSDS recovery с интеграцией — 2026-12-26

DevAgent остаётся отдельным C++ runtime-процессом; AutoMindAI взаимодействует
с ним через Runtime Control v1 по защищённому локальному IPC. Исходники двух
репозиториев не склеиваются в один бинарный модуль: это сохраняет отдельные
границы отказа, права доступа и жизненный цикл службы. Общими являются
контракт команд, формат APSDS Goals и правила неопределённого результата Submit.

В DevAgent продолжено устранение ошибок долговечного восстановления:

- ApsdsRuntime сохраняет fail-closed состояние при ошибке записи Planning
  Journal или Scheduler и разрешает новые Submit только после успешного restore.
- Если Planning Journal уже зафиксировал завершение, а Scheduler не смог
  сохранить Completed, повторный restore того же runtime выполняет
  reconciliation без опасного повторного Scheduler::load() во время
  активного Running.
- DeveloperAgent снимает ready при ошибках долговечных операций, требующих
  восстановления; обычный отказ политики сам по себе не переводит агент в not-ready.
- Scheduler сохраняет предыдущее in-memory состояние при неудачной загрузке
  SQLite. Аналогичный rollback добавлен в ветку миграции legacy snapshot:
  ошибка записи мигрированного состояния больше не очищает прежнюю очередь,
  счётчики и флаги паузы.
- Для восстановления после падения сохранена семантика at-least-once;
  обработчики с побочными эффектами должны использовать canonical APSDS task ID
  как ключ идемпотентности.

Изменения относятся к внутренней реализации DevAgent и не меняют Runtime
Control v1 wire contract. Клиент AutoMindAI продолжает трактовать потерю
результата Submit и серверный Error после dispatch как Indeterminate;
автоматический повтор Submit запрещён. Goals parser продолжает отклонять
неоднозначные записи.

**Проверка этого инкремента:** выполнен статический просмотр затронутых
участков apsds.cpp, developer_agent.cpp, scheduler.cpp, Runtime Control
server и IPC client. Добавленные fault-injection тесты присутствуют в исходниках,
но после последних изменений компиляция и CTest не запускались. Qt6 GUI/QML,
реальный IPC E2E, Unreal Engine 5.6 Editor Runtime и физическое оборудование
не проверялись. GitHub не использовался; объединение остаётся локальным на
сервере до восстановления доступа.

Дополнительная согласованность Blocked goal — 2026-12-26:
при блокировке DevAgent теперь отменяет ожидающие APSDS задачи в Scheduler;
при восстановлении отмена Pending/Paused повторяется, если предыдущая запись
отмены не удалась. Выполняющийся handler не прерывается принудительно, а
оставляет runtime в fail-closed состоянии до безопасного завершения/разбора.
Для этого добавлен отдельный APSDS regression test; он ещё не запускался.

## Проверка интеграции 2026-12-27

- Прямой `DevAgentApsdsClient` подключён к установленной systemd-службе через её фактический сокет `/run/automindai-devagent-ipc/control.sock`. Сокет принадлежит пользователю `automindai`, группа `ubuntu`, режим `0660`; каталог имеет режим `0750` и не доступен на запись группе/прочим.
- Исправлено несоответствие политики клиента и службы: клиент допускает приватный same-user сокет `0600` либо строго `0660`, если группа сокета присутствует среди групп процесса; владелец и группа родительского каталога должны совпадать с владельцем и группой сокета, каталог не должен быть group/world-writable, setuid/setgid/sticky-флаги сокета запрещены. После connect UID peer обязан совпадать с UID владельца сокета.
- Добавлены проверки разрешённых режимов `0600`/`0660`, отказа для `0640`/`0666`, а также опциональный live smoke через `AUTOMINDAI_TEST_REAL_SOCKET` для команд Status и Goals. Live IPC от `ubuntu` к systemd-службе прошёл. CLI Status/Goals с явным `--control-socket` также прошли: `healthy=true`, `active_workers=2`, `worker_failures=0`, `goals=0`.
- AutoMindAI Core Release build: `cmake --build build-audit --parallel 1` — успешно; CTest — **101/101 passed** после IPC-инкремента.
- Android Gradle `:app:testDebugUnitTest --rerun-tasks --no-daemon --max-workers=1` — **BUILD SUCCESSFUL**, 93 теста, 0 failures/errors, 0 skipped. `:app:assembleDebug` — **BUILD SUCCESSFUL** (41 actionable tasks: 4 executed, 37 up-to-date). APK `/home/ubuntu/AutoMindAI/android/app/build/outputs/apk/debug/app-debug.apk` прошёл `apksigner verify` (APK Signature Scheme v2), ZIP integrity и проверку AndroidManifest; внутри присутствуют 6 ARM64 и 6 x86_64 native libraries.
- Qt6 development packages и `qmllint` отсутствуют. Поэтому desktop Qt/QML target не включён в CMake и изменения `ChatController`, Qt CLI client и QML панели пока не прошли компиляцию или runtime-тест. Это остаётся блокирующим пунктом перед объявлением полной GUI-интеграции готовой.
- Android `:app:lintDebug --offline --no-daemon --max-workers=1` дошёл до анализа main/debug, androidTest и unitTest source sets, но был остановлен примерно через 10 минут из-за длительного CPU/RAM-нагруженного UAST-анализа; итогового lint report нет. Lint не отмечен как успешный.
- Изоляция произвольного кода DevAgent по-прежнему закрыта: user namespaces на хосте запрещены. Групповой IPC доступ не ослабляет sandbox policy.

## Локальное объединение исходников на сервере — 2026-12-27

- Незакоммиченные изменения AutoMindAI и DevAgent сохранены в `/home/ubuntu/automindai-local-merge-backup-20261227/` (отдельные patch, архив untracked-файлов, status и исходный HEAD для каждого репозитория).
- В `AutoMindAI-DevAgent` ветка `feature/server-auto-installer` fast-forward-слита в локальную `main` на `4be5303`; после исправления Release test configuration вершина DevAgent `main` обновлена до `7f1e80a`. Ветка содержит полный исходный проект, включая APSDS, runtime, scheduler, resource monitor, audit log, sandbox executors, Build/Test Engine, tests, deploy installer и systemd unit.
- В AutoMindAI создана локальная интеграционная ветка `integration/devagent-local-20261227`. DevAgent импортирован как Git subtree в `devagent/` из локального репозитория, без сетевого доступа и без удаления отдельного рабочего репозитория.
- Добавлен CMake-переключатель `AUTOMINDAI_BUILD_DEVAGENT` (OFF по умолчанию). При включении собирается отдельный executable `automindai-devagent` и подключаются тесты DevAgent; Android build намеренно не включает серверную службу.
- Проверки до импорта: AutoMindAI Release build и CTest **104/104 passed**; DevAgent CTest **26/26 passed**; `git diff --check` для двух feature-коммитов DevAgent прошёл.
- На момент первичного импорта совместная проверка была ещё запланирована; фактический результат приведён в следующем разделе. Qt6 GUI/QML по-прежнему не проверены: Qt6 development SDK отсутствует.
- Импорт исходников не означает установку новой systemd-службы: текущая системная служба не заменялась и не перезапускалась. Публикация в GitHub не выполнялась.

## Итоговая совместная Release-проверка — 2026-12-27

- Первая объединённая Release-проверка выявила ошибку тестовой конфигурации DevAgent: `NDEBUG` отключал `assert`, в том числе выражения подготовки Unix socket fixture; `automindai_systemd_notifier_tests` зависал. Это не было ошибкой runtime DevAgent.
- В DevAgent добавлено отключение `NDEBUG` для всех test targets (`/UNDEBUG` для MSVC, `-UNDEBUG` для остальных компиляторов) и 10-секундный timeout для systemd notifier test. Исправление закоммичено в отдельный репозиторий (`7f1e80a`) и импортировано в subtree `devagent/`.
- Проверка исправленного Release target `automindai_systemd_notifier_tests` — **1/1 passed** за 0,04 секунды.
- Объединённая Release-сборка AutoMindAI + DevAgent (`AUTOMINDAI_BUILD_DEVAGENT=ON`, один worker) завершилась с кодом **0**.
- Объединённый CTest: **130/130 passed**, 0 failures, 29,58 секунды. Включает 104 теста AutoMindAI и 26 тестов DevAgent.
- Qt6 development SDK отсутствует; desktop GUI/QML и Qt IPC client не собирались и не проверялись. Android и Unreal runtime не запускались в этой совместной проверке.
- Systemd-служба `/usr/local/bin/automindai-devagent` не заменялась и не перезапускалась. Импортированный DevAgent собирается в `devagent/automindai-devagent`; развёртывание бинарника и systemd unit остаётся отдельным шагом.
- Защищённые MHR/анатомические ресурсы не менялись. GitHub и внешняя публикация не использовались.
