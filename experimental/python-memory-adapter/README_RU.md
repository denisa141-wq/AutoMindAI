# AutoMindAI — экспериментальный PostgreSQL-адаптер памяти

Этот каталог содержит автономный Python-прототип. Он не подключён к основному C++20/Qt runtime и не заменяет основную архитектуру AutoMindAI.

## Состав
- `automindai_memory.py` — доменная модель, строгая валидация и SQLite offline/test adapter.
- `postgres_memory_repository.py` — DB-API 2.0 PostgreSQL adapter с параметризованными запросами, транзакциями и гарантированным закрытием курсора.
- `migrations/001_create_memory_schema.sql` — версия 1 схемы PostgreSQL.
- `tests/` — контрактные тесты и регрессионные проверки найденных дефектов.

## Использование
Передайте фабрику соединений DB-API 2.0, например `psycopg.connect`, в `PostgresMemoryRepository`. Перед использованием выполните `migrate()` на тестовой БД. DSN и пароль должны храниться вне исходного кода.

## Результат аудита
Исправлено:
1. Некорректное SQL-экранирование LIKE в PostgreSQL: используется односивольный escape `!`, экранируются `!`, `%` и `_`.
2. Курсоры закрываются через `finally`, в том числе при ошибке `execute()`.
3. Доменная модель отклоняет NaN/Infinity, неверные типы, некорректные временные метки, теги и `user_approved`.
4. TTL должен быть положительным конечным числом; `limit` проверяется и ограничивается диапазоном 1–100.
5. PostgreSQL-строки после чтения повторно проходят доменную валидацию.

## Проверки
- Python compileall: PASS.
- pytest для этого адаптера: 11 тестов PASS.
- Полный ранее сохранённый этап 14: 93 теста PASS.
- PostgreSQL server/psycopg integration: NOT RUN.
- Unreal Engine native build: NOT RUN.

SQLite остаётся offline/test адаптером. Qdrant, embeddings, реальная синхронизация PostgreSQL↔Qdrant и подключение к основному C++ runtime не реализованы в этом пакете.
