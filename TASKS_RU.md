# AutoMindAI — общий список задач

Статусы: `Открыта`, `В работе`, `На проверке`, `Заблокирована`, `Готова`.

| ID | Направление | Задача | Приоритет | Статус | PR / ветка | Следующий шаг |
|---|---|---|---|---|---|---|
| AM-001 | GitHub | Интегрировать Android avatar, voice, general chat и persistent history поверх актуального main | Критический | На проверке | PR #558 | Объединение с manifest mainline выполнено локально; опубликовать новый head, дождаться всех CI checks и только затем merge |
| AM-002 | APK | Собрать рабочий APK | Критический | На проверке | PR #558 | 204 unit tests, assembleDebug и instrumentation APK успешно; device instrumentation заблокирован незавершённой загрузкой PackageManager в TCG AVD |
| AM-003 | Chat | Универсальный текстовый диалог с локальным и облачным ИИ | Высокий | В работе | PR #555 включён в #558 | Общий system prompt и SQLite history; проверить живой провайдер и сохранение истории на телефоне |
| AM-004 | Voice | Сквозной AudioRecord → STT → AI → TTS → playback | Критический | В работе | PR #546 включён в #558 | Unit/build успешны; проверить Speech Gateway, TLS, токен, микрофон, playback и повторный цикл на устройстве |
| AM-005 | Avatar | Согласовать 2D и 3D presentation state | Высокий | В работе | PR #539 слит | Реальный GPU и визуальный smoke test; не выдавать test morph за production lip-sync |
| AM-006 | Avatar | Подключить production phoneme/viseme alignment для MHR 3D | Высокий | Открыта | — | Подключить реальные alignment timestamps от STT/TTS и проверить sync с mouth channels |
| AM-007 | DevAgent | Интегрировать Candidate Snapshot/Patch Verifier | Высокий | Готова | DevAgent PR #98 слит | Linux/Windows CI прошли; проверить end-to-end workflow на актуальном runtime |
| AM-008 | Backend | Ввести Chat Gateway | Высокий | На проверке | PR #553 | 65 локальных mock tests прошли; дождаться GitHub CI, затем настроить безопасный production deployment и секреты вне Git |
| AM-009 | Backend | Проверить Speech и Memory Gateway runtime, модели, TLS, PostgreSQL и Qdrant | Критический | Заблокирована | PR #553 / backend | Источники и mock tests есть; production server, credentials и модели не подтверждены |
| AM-010 | WebSocket | Проверить bearer auth и bounded reconnect | Средний | На проверке | PR #549 | Клиентская часть есть; нужен совместимый серверный WebSocket endpoint и identity/revocation adapter |
| AM-011 | Background voice | Отдельный microphone foreground service | Средний | Открыта | Draft PR #559 | Проверить Android permissions, Stop notification и отсутствие двух конкурирующих AudioRecord |

## Правила ведения
- Не закрывать задачу без тестов или фактической проверки.
- В каждой задаче указывать ветку/PR и конкретный результат проверки.
- Не хранить секреты в GitHub; bearer tokens должны храниться в Android Keystore или серверном secret store.
- Автомобильную диагностику не включать в текущий этап.
