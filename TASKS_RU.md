# AutoMindAI — общий список задач

Статусы: `Открыта`, `В работе`, `На проверке`, `Заблокирована`, `Готова`.

| ID | Направление | Задача | Приоритет | Статус | Ветка/PR | Проверка / следующий шаг |
|---|---|---|---|---|---|---|
| AM-001 | GitHub | Свести Android avatar, voice, general chat и conversation history в одну интеграцию | Критический | На проверке | PR #539 уже слит; PR #546 + #543 + общий prompt из #555 подготовлены в integration ветке | Локальные тесты пройдены; открыть PR и дождаться GitHub Actions |
| AM-002 | APK | Собрать рабочий Android APK | Критический | На проверке | Android integration | `assembleDebug` и `assembleDebugAndroidTest` прошли; проверить CI и установить APK на физическое устройство |
| AM-003 | Chat | Универсальный текстовый диалог с локальным и облачным ИИ | Высокий | В работе | PR #555 prompt + #543 history + #546 voice | Общие prompts и ConversationHistoryStore; проверить живые ответы и сохранение истории на устройстве |
| AM-004 | Voice | Сквозной AudioRecord → STT → AI → TTS → playback | Критический | В работе | PR #546 + интеграция | 204 Android unit tests прошли; проверить gateway credentials/models/TLS и полный цикл на телефоне |
| AM-005 | Avatar | Согласовать 2D и 3D presentation state | Высокий | В работе | PR #539 слит | Локальный build и contract tests прошли; проверить мимику/глаза/жизненный цикл на реальном GPU |
| AM-006 | Avatar | Подключить production phoneme/viseme alignment для MHR 3D | Высокий | Открыта | — | Нужны реальные alignment timestamps от STT/TTS; не подменять их синтетической анимацией |
| AM-007 | DevAgent | Интегрировать Candidate Snapshot/Patch Verifier | Высокий | Готова | DevAgent PR #98 слит | Linux и Windows CI прошли; затем провести end-to-end цикл на актуальном main |
| AM-008 | Backend | Проверить production Speech Gateway deployment, модели, TLS и токен | Критический | Заблокирована | PR #551 / backend | Источник и тесты есть; production runtime и секреты доступа не подтверждены |
| AM-009 | Integration | Проверить совместимость Android, backend, speech, memory и avatar APIs | Высокий | В работе | Integration / PR #551 | После GitHub Actions провести end-to-end device и server checks |
| AM-010 | WebSocket | Проверить bearer auth и bounded reconnect | Высокий | На проверке | PR #549 | Проверить server auth contract и CI; не объединять с HTTP speech flow без необходимости |
| AM-011 | Background voice | Проверить отдельный microphone foreground service | Средний | Открыта | Draft PR #552 | Проверить Android permissions, уведомление Stop, отсутствие двух параллельных AudioRecord owners |

## Правила ведения
- Не закрывать задачу без тестов или фактической проверки.
- Записывать ветку/PR и конкретный результат проверки.
- Не хранить секреты в GitHub; bearer tokens остаются в Android Keystore.
- Автомобильную диагностику не включать в текущий этап.
