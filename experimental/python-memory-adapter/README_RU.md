# AutoMindAI — экспериментальный Python-адаптер памяти (этап 14)

Эта папка содержит автономный прототип доменной модели памяти и PostgreSQL-адаптер. Она не заменяет основную C++20/Qt-архитектуру AutoMindAI и не включена автоматически в desktop runtime.

## Состав
- `automindai_memory.py`: модель MemoryRecord, валидация, протоколы репозитория и семантического индекса, SQLite offline/test adapter.
- `postgres_memory_repository.py`: PostgreSQL DB-API adapter с транзакциями, rollback, параметризованными запросами, JSONB tags и ограничением выборки.
- `migrations/001_create_memory_schema.sql`: схема PostgreSQL версии 1 и индексы.

## Использование
Передать в `PostgresMemoryRepository` фабрику соединений DB-API 2.0, например `psycopg.connect`. Выполнить `migrate()` на тестовой БД до подключения приложения. DSN и пароль хранить вне исходного кода, в защищённой конфигурации.

## Статус проверки
Исходный архив прототипа: 93 pytest tests passed; Python compileall passed; avatar rig contract validator passed. Тесты PostgreSQL используют DB-API mocks. Реальный PostgreSQL server/psycopg integration test не выполнялся. Unreal Engine native build не выполнялся. Qdrant adapter и embedding provider не реализованы в этом этапе.

Основная архитектура репозитория остаётся C++20/Qt; этот Python prototype опубликован в отдельной experimental-папке, чтобы не смешивать его с production runtime.
