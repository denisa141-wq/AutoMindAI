# AutoMindAI — архитектура проекта

Документ отражает известные по текущему репозиторию компоненты. Точный публичный контракт и зависимости каждого модуля фиксировать по исходному коду и тестам, а не по названию каталога.

## Компоненты

| Область | Известное расположение | Ответственность / граница |
|---|---|---|
| Android APK | `android/` | UI, permissions, локальные настройки, сессия пользователя |
| Chat client | `android/app/src/main/java/com/automindai/ai/` | Выбор локального/cloud provider, отправка сообщений и failover |
| Chat Gateway | `server/chat_gateway/` | Bearer auth и OpenAI-compatible proxy; provider secret хранится только на сервере |
| Speech Gateway | `server/speech_gateway/` | STT/TTS HTTP API, Faster-Whisper и Qwen3-TTS |
| Memory Gateway | `server/memory_gateway/` | API памяти, PostgreSQL persistence, Qdrant vector search/outbox |
| Avatar 2D | `android/app/src/main/java/com/automindai/AvatarPortraitView.kt` и связанные классы | Portrait/GIF, выражения и визуальное состояние |
| Avatar 3D | `android/app/src/main/java/com/automindai/avatar/` | MHR/Filament runtime и жизненный цикл 3D-аватара |
| Bevy preview | `tools/bevy-mhr-preview/` | Отдельный preview/contract для MHR; не считать автоматически частью Android runtime |
| Learning pipeline | `training_engine/` | Подготовка данных, проверки leakage, SFT/DPO и preflight |
| DevAgent | отдельный репозиторий `AutoMindAI-DevAgent` и интеграционные материалы в AutoMindAI | Анализ, тестирование и безопасная подготовка изменений; не выполнять неограниченный произвольный код |

## Серверные интерфейсы
Конфигурации репозитория описывают следующие локальные порты; их наличие в конфигурации не подтверждает работающий runtime:
- Speech Gateway: 8765.
- Memory Gateway: 8766.
- Chat Gateway: 8767.
- PostgreSQL: 5432 внутри приватной сети.
- Qdrant: 6333 внутри приватной сети.

Проверять реальные маршруты, auth, readiness и версии по README/OpenAPI конкретного сервиса. Не публиковать PostgreSQL/Qdrant напрямую в интернет.

## Границы и безопасность
- Android получает только клиентские bearer-токены; provider secrets остаются на сервере.
- Внешние endpoint использовать через HTTPS.
- Секреты и production `.env` не хранить в Git.
- Долговременные данные БД и Qdrant должны иметь persistent volumes и проверенные backup/restore.
- Chat, Speech и Memory Gateway имеют разные контракты и должны покрываться отдельными contract/integration tests.
- Состояния voice/chat должны быть едиными для 2D/3D avatar UI; не дублировать бизнес-логику в каждом renderer.
- Изменения API сначала согласовать и покрыть тестом совместимости.

## Проверки интеграции
- Android unit/instrumentation + APK build.
- Gateway test runner и тесты каждого сервиса.
- WebSocket reconnect/auth tests.
- Avatar contract tests.
- DevAgent unit/integration/sandbox tests.
- Сквозной сценарий на реальном Android и настроенном сервере.
