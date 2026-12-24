# AutoMindAI — экспериментальные адаптеры структурированной и семантической памяти

Этот каталог содержит автономный Python-прототип. Он не подключён к основному C++20/Qt runtime и не заменяет основную архитектуру AutoMindAI.

## Состав
- `automindai_memory.py` — доменная модель, строгая валидация и SQLite offline/test adapter.
- `postgres_memory_repository.py` — DB-API 2.0 PostgreSQL adapter с параметризованными запросами, транзакциями и гарантированным закрытием курсора.
- `qdrant_memory_index.py` — экспериментальный Qdrant REST adapter: хранит вектор и минимальную ссылку на PostgreSQL-запись; текст памяти в payload не копируется.
- `migrations/001_create_memory_schema.sql` — версия 1 схемы PostgreSQL.
- `tests/` — контрактные тесты и регрессионные проверки.

## Использование PostgreSQL
Передайте фабрику соединений DB-API 2.0, например `psycopg.connect`, в `PostgresMemoryRepository`. Перед использованием выполните `migrate()` на тестовой БД. DSN и пароль должны храниться вне исходного кода.

## Использование Qdrant
`QdrantMemoryIndex` реализует контракт `SemanticMemoryIndex`. Он использует переданную функцию embeddings, проверяет размерность и конечность вектора, принимает только HTTPS (либо HTTP на loopback), не следует HTTP redirects, ограничивает тела запросов/ответов 2 MiB и проверяет JSON на повторяющиеся ключи. Идентификаторы доменной памяти детерминированно преобразуются в UUID, поскольку Qdrant принимает point ID только как UUID или unsigned integer. В payload остаются только `memory_id`, `embedding_provider_id`, `category`, `source` и `importance`; исходный текст хранится в PostgreSQL. Поиск фильтрует точки по ID embedding provider, чтобы не смешивать векторы разных моделей.

Перед использованием нужно вызвать `ensure_collection()`. Существующая коллекция с другой размерностью или метрикой отклоняется — автоматическое удаление/пересоздание запрещено. API key передаётся только в заголовке `api-key` и не включается в URL.

Это пока экспериментальный Python adapter: он не подключён к основному C++20 ConversationEngine, не устанавливает Qdrant и не создаёт облачную базу автоматически.

## Результат аудита
Сохранены ранее внесённые проверки SQL LIKE escaping, закрытия курсоров в `finally`, транзакционного rollback, валидации NaN/Infinity, типов и TTL. Qdrant adapter дополнительно ограничивает протокол, redirects, размеры тел, JSON, point IDs и payload metadata.

## Проверки
- pytest: 33 теста PASS; 1 PostgreSQL/Qdrant service integration test SKIPPED locally (requires live services), enabled in CI.
- Python compileall/py_compile: PASS.
- PostgreSQL server/psycopg integration: NOT RUN.
- Qdrant server integration and real embedding model: NOT RUN.
- C++/Qt/Unreal integration: NOT RUN.

SQLite остаётся offline/test адаптером. PostgreSQL и Qdrant пока не являются production хранилищами основного C++ runtime.


## Согласованность PostgreSQL и Qdrant
Каждый upsert, delete и prune_expired создаёт событие в outbox в той же транзакции, что и изменение основной таблицы. Отдельный PostgresQdrantMemorySync обрабатывает события с at-least-once семантикой, lease, SKIP LOCKED и exponential backoff. События одного memory_id сохраняют порядок; ошибки Qdrant не отменяют каноническую запись. Диагностика хранит только безопасный класс ошибки, без текста исключения.


GitHub Actions запускает disposable PostgreSQL 16 и Qdrant 1.12.5 и выполняет end-to-end проверку миграции, transactional outbox, upsert/search/delete через реальный Qdrant REST API. Локально этот тест пропускается, если переменные AUTOMINDAI_TEST_POSTGRES_DSN и AUTOMINDAI_TEST_QDRANT_URL не заданы.


Qdrant collection initialization tolerates a concurrent create (HTTP 409) by re-reading and validating the winner's schema; it does not overwrite or delete the collection.


Для защиты личных данных SQLite и PostgreSQL repositories отклоняют запись MemoryRecord без user_approved=True. В C++ ConversationEngine уже действует аналогичное требование явного согласия.


Дополнительный PostgreSQL integration test использует два независимых соединения и проверяет, что второй worker не обгоняет незавершённое событие для того же memory_id, но может обработать независимую запись.
