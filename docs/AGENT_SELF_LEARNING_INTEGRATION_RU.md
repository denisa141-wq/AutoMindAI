# AutoMindAI — интеграция самостоятельного обучения агента

Дата исследования: 2026-12-19  
Статус: выбран внешний исследовательский компонент; проектирование интеграции добавлено. Самообучение весов в production ещё НЕ реализовано.

## 1. Решение

Для экспериментов по улучшению поведения AutoMindAI выбран **Microsoft Agent Lightning v1.0**:
- репозиторий: https://github.com/microsoft/agent-lightning
- лицензия репозитория: MIT;
- назначение: сбор траекторий работы реального агента и оптимизация его поведения через reinforcement learning и другие методы;
- архитектура v1.0: API Gateway, Rollout Controller и Trainer;
- training stack опирается на verl и vLLM; полноценное обучение требует отдельной подготовленной GPU-среды.

Agent Lightning не встраивается в C++ runtime как обязательная библиотека и не запускается автоматически на пользовательском ПК. Он рассматривается как отдельный экспериментальный training plane, подключаемый через ограниченный gateway. Это сохраняет возможность работать без GPU и без сервиса обучения.

Официальные источники:
- https://github.com/microsoft/agent-lightning
- https://microsoft.github.io/agent-lightning/
- https://github.com/microsoft/agent-lightning/blob/main/docs/05-basics.md

## 2. Что остаётся внутри AutoMindAI

Не заменять существующие компоненты:
- C++20 AgentOrchestrator и AgentRegistry;
- ConversationEngine и текущие LLM provider adapters;
- LocalKnowledgeStore, SemanticMemory, MemoryCandidateExtractor и MemoryReconciler;
- LearningReviewQueue и CreatorApprovalQueue;
- BackgroundJobStore, LearningJobScheduler и BackgroundJobService (последний находится в отдельном PR до слияния);
- EmotionAvatarComponent, AvatarFaceAnimationComponent, FaceCurveDriverComponent, MHR Expression Runtime Adapter;
- существующие MHR/анатомические assets и Legacy/Backup.

Agent Lightning получает только отобранные учебные траектории. Он не становится владельцем персональной памяти, идентичности, эмоционального состояния или skeletal/skin-weight данных аватара.

## 3. Контур обучения

1. **Capture** — AutoMindAI записывает ограниченную траекторию: тип задачи, версию модели/промпта, использованные инструменты, проверяемый результат, тесты, оценку и provenance.
2. **Privacy gate** — до экспорта удаляются секреты, токены, пароли, персональные и автомобильные идентификаторы. Реальные разговоры и диагностические данные не передаются внешнему training host без отдельного подтверждения создателя.
3. **Approval gate** — в обучение допускаются только синтетические данные или наборы, отдельно одобренные для конкретного training run. Одобрение изменения памяти не означает одобрения использования данных для обучения.
4. **Rollout** — изолированный runner исполняет задания на тестовых/симуляционных средах. Не использовать реальные ECU write/flash/coding, OS administration, пользовательские файлы или реальное управление аватаром во время обучения.
5. **Scoring** — оценка по correctness, regression tests, tool success, source provenance, safety, latency и resource use. Для аватара дополнительно: согласованность эмоции/голоса/анимации и прохождение avatar contract tests. Не оптимизировать эмоциональную зависимость, длительность общения или давление на пользователя.
6. **Training** — Agent Lightning обучает только экспериментальную копию policy/model adapter в отдельной среде. Не изменяет рабочие веса и prompts.
7. **Evaluation** — кандидат проходит фиксированный holdout benchmark, safety suite, C++/Qt/Android tests и regression tests. Набор обучения и holdout набор должны быть разделены.
8. **Proposal** — результат, метрики, происхождение данных, hashes и rollback plan оформляются как предложение в существующей очереди подтверждений.
9. **Activation** — только после явного подтверждения создателя и атомарного переключения версии. При регрессии — откат на предыдущую версию.

## 4. Интеграционные границы

### C++ runtime
C++ остаётся управляющим ядром. Нужен отдельный provider-neutral интерфейс ITrainingGateway / TrainingRunClient с операциями:
- проверить доступность training gateway;
- отправить только одобренную траекторию;
- создать/получить состояние training run;
- получить immutable candidate artifact manifest;
- получить метрики и отчёт оценки.

Сетевой транспорт должен быть выключен по умолчанию. Секреты хранятся в системном хранилище/переменных окружения, не в JSON-конфигурации и не в логах.

### Фоновые задачи
Планируемое соответствие:
- Research — поиск и проверка источников, без исполнения загруженного кода;
- KnowledgeIndex — индексация утверждённых технических знаний;
- Benchmark — воспроизводимая оценка policy/model candidate;
- CodeAnalysis — статический анализ и анализ тестов;
- отдельный Training job kind можно добавить позднее после определения лимитов и политики данных.

Обработчик Agent Lightning должен регистрироваться как доверенный встроенный handler. Он не должен запускать произвольный скрипт из очереди. Если нет OS-level изоляции и GPU budget, training job остаётся недоступным/Paused.

### 3D-аватар
Agent Lightning может оптимизировать выбор диалога, управляющих параметров эмоции и таймингов анимации только по детерминированным тестовым сценариям и утверждённым синтетическим траекториям. Он не меняет:
- костную иерархию MHR;
- Skin Weights;
- геометрию, пропорции, мышцы и сухожилия;
- rig manifest и morph contract;
- Unreal assets и рабочие анимационные графы.

Любое изменение этих ресурсов остаётся отдельной задачей разработки с анатомическим и визуальным аудитом.

## 5. Рассмотренные альтернативы и лицензии

| Компонент | Лицензия / назначение | Решение |
|---|---|---|
| Microsoft Agent Lightning | MIT; agent training / RL / optimization | Выбран как отдельный экспериментальный training plane |
| Letta / Letta Code | Apache-2.0; stateful agents, persistent memory, skill/context evolution | Не добавлять как вторую memory system: AutoMindAI уже имеет собственные memory/reconciliation компоненты. Изучать отдельные идеи, если появится конкретный gap |
| Amica | MIT; 3D conversational avatar interface, speech recognition/synthesis | Сохранять как technical reference; не импортировать целое приложение |
| Utsuwa | AGPL-3.0-or-later; VRM companion app | Не копировать и не вендорить исходники в AutoMindAI без отдельного лицензионного решения; использовать только как architecture reference |

Источники:
- https://github.com/letta-ai/letta-code
- https://github.com/semperai/amica
- https://github.com/JuiceBoxxGames/utsuwa
- https://www.utsuwa.ai/terms

## 6. План внедрения

### Phase A — подготовка (этот документ)
- зафиксировать выбранный framework и лицензии;
- определить privacy, approval и rollback boundaries;
- не добавлять тяжёлые зависимости в C++/Android build.

### Phase B — data contract
- определить версионированный формат trajectory;
- реализовать redaction и allowlist полей;
- добавить synthetic-only режим по умолчанию;
- покрыть schema/secret/PII rejection тестами.

### Phase C — training gateway
- отдельный Python service/worker с pinned dependencies;
- локальный/удалённый endpoint с аутентификацией;
- выключен по умолчанию, ограничение времени, памяти, GPU и стоимости;
- отсутствие доступа к production files, credentials, ECU и avatar assets.

### Phase D — experiment integration
- подключить rollout capture к AgentOrchestrator и безопасным avatar simulation events;
- добавить deterministic scoring и holdout evaluation;
- подключить background job lifecycle только после подтверждения worker и resource controls.

### Phase E — approval and activation
- immutable candidate artifacts + hashes;
- creator approval для каждого конкретного candidate;
- атомарное переключение и проверенный rollback;
- журнал обучения и воспроизводимый отчёт.

### Phase F — hardware validation
- проверить на отдельном GPU host;
- проверить fallback без trainer: обычный AutoMindAI должен продолжать работу;
- UE 5.6 Editor/runtime остаётся SKIPPED по указанию создателя, пока не выполнена отдельная проверка.

## 7. Критерии готовности

Интеграция считается реализованной только после:
- versioned trajectory schema и тестов privacy filtering;
- повторяемого synthetic rollout;
- рабочего training gateway в изолированной среде;
- успешного training run на тестовом наборе;
- независимого holdout benchmark с отсутствием safety/regression деградации;
- одобренного creator proposal и подтверждённого rollback;
- проверки, что приложение работает при выключенном training service.

На момент добавления этого документа:
- исследование и архитектурное решение — выполнено;
- offline trajectory validator/exporter v1 добавлен; 11 локальных unit tests и py_compile пройдены;
- отдельный GitHub Actions workflow добавлен для проверки data contract;
- Agent Lightning не установлен и не запускается;
- C++ gateway, runtime rollout capture, trainer service и реальные training runs — не реализованы;
- production model/prompt/avatar assets не изменялись;
- UE 5.6 Editor/runtime — SKIPPED.
