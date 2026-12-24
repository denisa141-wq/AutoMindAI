# Отчёт реализации Qdrant memory adapter

Дата: 2026-12-24
Ветка: feat/postgres-qdrant-memory-adapters

## Реализовано
- REST-адаптер `QdrantMemoryIndex` для существующего `SemanticMemoryIndex` протокола.
- Создание коллекции только при HTTP 404; существующая коллекция с неверной размерностью или distance отклоняется без удаления.
- HTTPS обязателен для удалённых endpoint; HTTP разрешён только на loopback.
- HTTP redirects запрещены; API key передаётся только в заголовке.
- Ограничение тела запроса/ответа 2 MiB, timeout 0.1–30 s, размерности до 65536, input text до 32 KiB.
- JSON duplicate keys и невалидные числовые константы отклоняются.
- Domain IDs стабильно преобразуются в UUID point IDs, оригинальный ID остаётся в payload.
- Payload содержит только memory_id, embedding_provider_id и ограниченный набор метаданных; исходный текст не передаётся Qdrant.
- Поиск фильтруется по embedding_provider_id, чтобы не смешивать модели с одинаковой размерностью.
- Существующие PostgreSQL/SQLite адаптеры и их тесты сохранены.

## Проверки
- `python -m pytest -q`: 21 passed.
- `python -m compileall -q .`: PASS.
- `python -m py_compile *.py tests/*.py`: PASS.
- Реальные PostgreSQL/Qdrant серверы и реальная embedding модель: NOT RUN.
- Подключение к C++20 ConversationEngine: NOT IMPLEMENTED.
- UE 5.6 Editor Runtime: SKIPPED.

## Ограничения
Это контрактный Python adapter в experimental каталоге. Он не означает, что PostgreSQL/Qdrant уже стали production хранилищем C++ runtime. Для следующего этапа необходимы реальный интеграционный тест с сервисами, транзакционная координация PostgreSQL/Qdrant и миграция данных с проверкой отката.


## Этап outbox / retry worker
- Атомарные события upsert/delete и tombstones при TTL cleanup.
- Lease-based claim с per-memory ordering, SKIP LOCKED и повторной доставкой.
- Идемпотентный worker с capped exponential backoff; exception messages не сохраняются.
- Проверки после доработки: 33 pytest PASS, compileall и py_compile PASS.
- Реальные PostgreSQL/Qdrant и C++ runtime integration ещё не запускались.


## Реальная сервисная проверка в CI
Workflow поднимает PostgreSQL 16 и Qdrant 1.12.5; integration test проверяет schema migration, запись в PostgreSQL, доставку outbox, появление vector point, удаление и отсутствие результата поиска. В локальной среде без серверов тест помечен SKIPPED, а не PASS.


Дополнительно закрыта гонка одновременного создания Qdrant collection: HTTP 409 приводит к повторному GET и строгой проверке размерности/метрики. Регрессионный тест проверяет последовательность GET/PUT/GET.


## Согласие на сохранение
SQLite и PostgreSQL adapters теперь отклоняют upsert личной памяти без user_approved=True. Регрессионный тест подтверждает, что отказ происходит до открытия соединения PostgreSQL и до записи в SQLite.


Параллельная обработка проверена на двух реальных PostgreSQL соединениях: событие delete не может обогнать незавершённый upsert того же memory_id; независимая запись может обрабатываться вторым worker.
