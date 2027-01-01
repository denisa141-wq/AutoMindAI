# AutoMindAI — проверка реальной готовности обучения и саморазвития

Дата проверки: 2027-01-01
Проверенная ветка: `main`
Проверенный HEAD: `ff4bd5a3443d76258ffea607772d4c38f5b8461e`

## Краткий вывод

В проекте уже есть существенная инфраструктура обучения, но она **не доказывает непрерывное автономное самообучение в рабочем приложении**. На проверенном HEAD присутствуют Python Training Engine, FastAPI gateway, SFT/DPO trainers, candidate registry с Ed25519 approval, C++/Qt orchestrator, фоновые задания и DevAgent APSDS. При этом отсутствует подтверждение завершённого реального SFT/DPO запуска на целевом training host, успешной end-to-end передачи живых rollout, подключения внешних AI-консультантов к циклу обучения и автоматического запуска периодического обучения.

Ни один production model artifact не следует считать обновлённым или обученным только по факту наличия этих компонентов.

## Проверенное состояние

| Компонент | Состояние на проверенном HEAD | Что это доказывает |
|---|---|---|
| `training_engine/gateway/app.py` | FastAPI endpoints, API-key/loopback access control, payload limit, dataset snapshot, job state и candidate gate | Реализован gateway-код; доступность конкретного ML runtime и фактический запуск обучения отдельно не доказаны |
| SFT trainer | LoRA, response-only loss masking, проверка изменившихся trainable tensors | Реализован trainer path; реальное обучение не подтверждено |
| DPO trainer | TRL DPO path, проверка параметров и изменённых tensors | Реализован trainer path; реальное обучение не подтверждено |
| Dataset pipeline | Synthetic provenance manifests, validation, split и privacy redaction | Есть контролируемый формат данных; он не является сбором знаний из проверенных внешних источников |
| Evaluator / registry | Base-vs-candidate holdout evaluation, immutable candidate manifest, Ed25519 owner approval | Есть candidate gate; автоматическая активация не предусмотрена |
| C++/Qt TrainingOrchestrator | Loopback HTTP submit и polling job status | Desktop adapter существует; он не подтверждает, что gateway установлен и доступен |
| Learning scheduler | Durable job store, resource lease, registered native handlers | Есть инфраструктура фоновых задач; не все типы задач имеют production handlers |
| DevAgent APSDS | IPC/planning bridge и controlled proposal path | Интеграция планирования есть; remote goals намеренно не исполняются локально без отдельной проверки |
| Knowledge self-evolution | Проверка drift между локальной knowledge DB, vector index и graph, безопасная локальная переиндексация | Это обслуживание индексов, а не обучение параметров модели |
| External AI consultation | Provider-neutral architecture is present in roadmap; no verified end-to-end peer-consultation learning pipeline found | Не подтверждено |
| Scheduled autonomous learning | No verified recurring scheduler that gathers, validates, evaluates and proposes training runs end-to-end | Не подтверждено |

## Конкретные ограничения и блокировки

1. **Нет доказательства реального training run.** Документация `training_engine/README.md` прямо требует отдельную ML-среду, разрешённый model source и одобренный запуск. CI contract tests не заменяют реальный SFT/DPO эксперимент.
2. **Нет живого rollout ingestion в обучение.** Наличие synthetic trajectory exporter и тестовой фабрики не доказывает подключение реальных AgentOrchestrator/DevAgent result events к безопасному ingestion. Для первого этапа следует продолжать только synthetic fixtures; реальные пользовательские разговоры и автомобильные данные не включать.
3. **DevAgent не является сам по себе trainer.** APSDS planning, IPC, candidate diff и scheduler — управляющий/инженерный контур. Remote DevAgent goals в `ChatController` намеренно не зарегистрированы как локально исполняемый handler; это fail-closed ограничение.
4. **Knowledge maintenance не равно learning.** `initializeSelfEvolutionMaintenance` сверяет локальные записи, векторный индекс и knowledge graph и может инициировать безопасную переиндексацию. Это не меняет веса LLM и не создаёт обучающий dataset автоматически.
5. **Gateway deployment не подтверждён.** Termalin host `dsw-612728-5fdc9d59dd-s5zf2` зарегистрирован, но offline; последняя связь зафиксирована 2027-01-01 14:20 UTC. Поэтому проверить установленные ML packages, модель, доступную RAM/GPU, service health и запуск trainer на нём сейчас нельзя.
6. **Отдельный репозиторий DevAgent не подтверждён.** Запрос репозитория `denisa141-wq/DevAgent` вернул 404; доступный DevAgent находится в каталоге `devagent/` основного репозитория. Это не следует трактовать как потерю его кода.

## CI и проверки

На HEAD `ff4bd5a3443d76258ffea607772d4c38f5b8461e` найдены успешные GitHub Actions runs:
- AutoMindAI CI — success.
- AutoMindAI Qt build — success.

Это общие проверки указанного commit. Workflow `.github/workflows/training-engine.yml` отдельно запускает Python compileall и pytest для training engine, но успешный результат этого workflow на проверенном HEAD не подтверждён в рамках данного аудита. Workflow `.github/workflows/agent-learning-contract.yml` проверяет trajectory contract, а не обучение модели.

Локальные Python tests, C++ tests, APK build, GPU training и end-to-end gateway request в этой сессии не запускались. Не выдавать их за пройденные.

## Следующий инженерный порядок

### P0 — воспроизводимая проверка training plane
- Получить актуальный статус workflow `Training Engine Contract` и устранить все красные проверки.
- Проверить чистую установку `training_engine/requirements.txt` и `requirements-ml.txt` в отдельной среде Python 3.11.
- Запустить gateway в loopback-only режиме; проверить /health, authentication, dataset provenance, job lifecycle, interruption recovery и registry endpoints.
- Не включать обучение, пока preflight не подтвердит CPU/GPU runtime и разрешённую модель.

### P1 — настоящий контролируемый SFT/DPO smoke run
- Использовать только synthetic train/eval datasets с непересекающимися источниками.
- Запустить SFT и DPO отдельно на малой разрешённой модели/тестовом training host.
- Сохранить logs, model identity, dependency lock, hardware report, dataset hashes, baseline/candidate metrics и candidate artifact manifest.
- Проверить отклонение кандидата при holdout regression и невозможность активации без валидной Ed25519 подписи владельца.
- Не активировать candidate автоматически.

### P2 — проверяемое накопление знаний
- Ввести ingestion только из allowlist первичных источников и локальных документов, с URL/revision, датой получения, лицензией, хешем, происхождением и сроком актуальности.
- Разделить raw source, extracted claims, verified knowledge и training examples.
- Требовать независимую проверку фактов/версий, deduplication и conflict handling перед добавлением в knowledge store.
- Сохранять ссылки на источник и тесты, которыми знание было подтверждено.

### P3 — самооценка и внешние модели
- Добавить provider-neutral consultation interface с отдельным opt-in, бюджетами, таймаутами и запретом передачи секретов/персональных данных по умолчанию.
- Хранить независимые оценки, расхождения и evidence; мнение внешней модели не считать ground truth.
- Формировать SFT examples из подтверждённых исправлений; DPO pairs — только из явно ранжированных/проверенных предпочтений, а не синтетической случайной разницы.

### P4 — автономный scheduler
- Зарегистрировать конкретные встроенные handlers для research, knowledge ingestion, evaluation и training proposal.
- Сохранить приоритет foreground chat/voice, resource budgets, pause/cancel/checkpoint и durable audit.
- Scheduler может собирать и готовить candidate runs, но promotion остаётся отдельной подписанной операцией.

## Критерии готовности

Система может называться реально работающей системой контролируемого самообучения только после предъявления воспроизводимых доказательств всех пунктов:
- проверенный источник знаний с provenance;
- сохранённый и валидированный набор данных;
- фактически завершённый SFT и/или DPO run;
- независимые baseline/candidate evaluation metrics;
- сохранённый candidate artifact с manifest/hash;
- negative test на regression gate;
- negative test на отсутствие/неверную owner signature;
- успешная проверка rollback;
- подтверждённая интеграция gateway с приложением;
- журнал действий scheduler/DevAgent без несанкционированного исполнения.

До выполнения этих критериев статус — **«инфраструктура и контракты реализованы частично; реальное автономное самообучение не подтверждено»**.

## Дополнение после объединения training pipeline в main

После исходного аудита PR #554 был слит в main (merge commit c17c79df19665a489e2dc7bfae19e1bbd8fce2d7). В него вошли исправления group-aware holdout split, защиты от prompt leakage и preflight фактической готовности DPO runtime.

На последующей проверке актуального main (854e8a809462e63b30162431d36cacfa8e8797ee) выполнены:
- python -m compileall -q training_engine — успешно;
- python -m pytest -q training_engine/tests tests/test_synthetic_trajectory_factory.py — 71 passed, 5 subtests passed;
- python tools/update_file_manifest.py --check — успешно.

Это подтверждает прохождение тестов и проверок контрактов, но не реальный завершённый SFT/DPO training run, не получение production model artifact и не автономное изменение модели в рабочем приложении. Основной вывод исходного аудита остаётся в силе.
