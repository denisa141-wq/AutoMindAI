# C++ Training Gateway contract v1

Статус: локальный provider-neutral контракт; сетевой gateway и trainer не реализованы.

## Границы v1

- ITrainingGateway задаёт операции health, submit, status, candidate manifest и evaluation report.
- SyntheticTrajectoryDescriptor передаёт только непрозрачный ID неизменяемого локального артефакта, SHA-256, версию схемы, размер и количество записей. ID никогда не трактуется как путь или URL.
- Разрешена только классификация synthetic; creator-approved и неизвестные данные отклоняются.
- Лимиты контракта: схема 1, максимум 10 000 записей и 8 MiB на артефакт.
- DisabledTrainingGateway является реализацией по умолчанию: возвращает Disabled, не содержит сетевого транспорта, токенов или механизма загрузки.
- Candidate manifest и evaluation report являются только данными для последующей проверки. Контракт не содержит метода активации/промоушена модели.

## Что пока отсутствует

Не реализованы HTTP/WebSocket/gRPC транспорт, Python service, authentication, process/container isolation, upload, Agent Lightning trainer, GPU execution, holdout evaluation pipeline, candidate signing и rollback. Не следует считать этот контракт работающим обучением или удалённой передачей данных.

Python trajectory_export.py остаётся источником проверки содержимого JSONL. C++ v1 проверяет только метаданные артефакта; он не заменяет Python schema/privacy validator. Перед будущей передачей worker обязан повторно проверить содержимое и SHA-256.

## Безопасность

Реальные диалоги, память, микрофон, VIN, данные ЭБУ, credentials и Unreal/MetaHuman assets не допускаются. Секреты не помещаются в конфигурацию или логи. Нельзя запускать произвольный trainer/script внутри процесса приложения. Любая будущая сеть должна быть выключена по умолчанию и ограничена loopback до отдельного защищённого remote-mode дизайна.

## Проверки

Для нового C++ контракта добавлен training_gateway_contract_tests в CMake/CTest. CI должен компилировать и запускать только этот новый тест вместе с обычной сборкой. Успех теста не подтверждает наличие gateway/trainer. UE 5.6 Editor/runtime пропущен согласно проектному правилу.


---

# Обновление 20.12.2026 — подключён Training Engine

Описанный выше `ITrainingGateway`/`DisabledTrainingGateway` остаётся provider-neutral C++20 fallback-контрактом и сохранён для исходной совместимости. Рабочий desktop-путь теперь использует отдельный optional Qt adapter `TrainingOrchestrator`, подключённый к `LearningController`. Он отправляет SFT/DPO запросы на loopback FastAPI service и опрашивает состояние задания. Qt и Python ML-зависимости не добавляются в `automind_core`.

Python service размещён в `training_engine/`. Он поддерживает dataset validation, synthetic-only provenance sidecars, SFT/DPO trainers, независимый holdout evaluation, SHA-256 candidate registry и approval-gated activation/rollback. Запись разговоров выключена по умолчанию. Неизвестные/ручные dataset sidecars не принимаются gateway.

Важные ограничения:
- Для SFT/DPO требуется отдельный synthetic dataset с корректным sidecar. Для SFT holdout обязателен `datasets/eval.jsonl`; пересекающиеся SFT samples блокируют запуск.
- Candidate регистрируется только после прохождения holdout loss gate и не становится active автоматически.
- Реальное обучение требует установленных ML-зависимостей, разрешённой модели и достаточной RAM/VRAM. Контрактные тесты не заменяют реальный Qwen training run.
- API key не сохраняется в QSettings; Qt adapter допускает только loopback HTTP. Для удалённого размещения нужен отдельный TLS deployment.
