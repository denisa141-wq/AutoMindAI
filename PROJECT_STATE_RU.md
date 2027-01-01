# AutoMindAI — текущее состояние проекта

Дата проверки: 01.01.2027.

## Проверенное состояние Backend

- В репозитории есть Speech Gateway: Faster-Whisper STT и Qwen3-TTS, тесты проверяют API и mock-движки.
- В репозитории есть Memory Gateway: PostgreSQL как источник истины, Qdrant как векторный индекс, transactional outbox, reconciliation и dead-letter диагностика.
- Добавлен Chat Gateway: защищённый OpenAI Chat Completions-compatible proxy с серверным upstream URL/model/API key, независимым bearer token для Android, ограничениями размера/токенов/таймаутов и запретом redirect.
- Android `FailoverChatClient` уже использует OpenAI-compatible `/chat/completions`; для подключения Chat Gateway достаточно настроить cloud URL на `/v1` и сохранить gateway token в поле cloud API key. Изменение Android-кода для этого контракта не требуется.

## Проверки

- Speech Gateway: 9 тестов.
- Memory Gateway: 34 теста.
- Chat Gateway: 22 теста.
- Общий результат: 65/65 тестов пройдены локально в изолированном Python venv.
- Проверка `FILE_MANIFEST.txt`, компиляция Python и структура workflow выполняются отдельно перед публикацией изменений.

## Ограничения, которые не считаются исправленными

- Доступный Termalin host — Alibaba Cloud PAI DSW development environment, а не подтверждённый production host.
- На нём не подтверждены работающие PostgreSQL, Qdrant, Speech Gateway, Memory Gateway или Chat Gateway; открытые порты этих сервисов не обнаружены.
- Не проверены реальные provider credentials, загрузка весов, CUDA/TTS inference и end-to-end Android voice/chat over public TLS.
- Unit tests используют mock upstream и не доказывают доступность реальной модели.

## GitHub

- PR #550 закрыт как дублирующий и заменён PR #553.
- PR #553 содержит Chat Gateway, Backend Gateway CI, lazy-load fix для Sentence Transformers и документацию; открыт, ожидает GitHub Actions.
- Ветка `feat/backend-chat-gateway-20270101` перебазирована на актуальный `main` (`20fc3fa`); конфликтов с актуальной основной веткой не осталось.
