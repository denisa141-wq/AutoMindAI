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
