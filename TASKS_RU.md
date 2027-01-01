# AutoMindAI — общий список задач

Статусы: `Открыта`, `В работе`, `На проверке`, `Заблокирована`, `Готова`.

| ID | Направление | Задача | Приоритет | Статус | Ветка/PR | Проверка |
|---|---|---|---|---|---|---|
| AM-001 | GitHub | Провести аудит main, веток и PR | Высокий | В работе | PR #539 / #546 | PR #546 основан на актуальном head PR #539 |
| AM-002 | APK | Проверить сборку Android-приложения | Высокий | На проверке | PR #546 | Android APK/instrumentation workflow ожидают очередь; последняя правка ограничивает повторные ошибки до 8 попыток |
| AM-003 | Chat | Проверить текстовый диалог с ИИ | Высокий | В работе | PR #539 / #546 | Нужен device runtime |
| AM-004 | Voice | Сквозной AudioRecord → Faster-Whisper → AI → Qwen3-TTS → playback | Критический | На проверке | PR #546 | CI ожидается; затем реальный gateway и Android device |
| AM-005 | Avatar | Проверить 2D-аватар | Высокий | В работе | PR #539 / #546 | 2D speaking state подключён; проверить устройство |
| AM-006 | Avatar | Подключить phoneme/viseme lip-sync для MHR 3D | Высокий | Открыта | — | Нужны alignment timestamps от TTS |
| AM-007 | DevAgent | Провести аудит DevAgent | Высокий | Открыта | — | Отдельный этап |
| AM-008 | Backend | Проверить Speech Gateway deployment, модели, TLS и токен | Критический | Заблокирована | PR #546 | Termalin Connector offline; deployment runtime не проверен |
| AM-009 | Integration | Проверить совместимость модулей | Средний | Открыта | — | После Android CI |
| AM-010 | WebSocket | Добавить bearer auth и bounded reconnect в ChatSocketClient либо перейти на authenticated audio WS contract | Высокий | Открыта | — | Нужен подтверждённый серверный контракт |

## Правила ведения
- Не закрывать задачу без тестов или фактической проверки.
- Записывать ветку/PR и конкретный результат проверки.
- Не хранить секреты в GitHub; bearer tokens остаются в Android Keystore.
- Автомобильную диагностику не включать в текущий этап.
