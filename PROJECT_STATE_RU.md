# AutoMindAI — текущее состояние проекта

Дата обновления: 2027-01-01

## Репозитории и текущие ревизии
- Основной репозиторий: https://github.com/denisa141-wq/AutoMindAI
- Текущий `main`: `d736704474254f7e5e61681dd522dc291bc64c6e` — в него уже слит authenticated Chat Gateway.
- Android-интеграция: PR #558, ветка `integration/android-general-chat-voice-history-20270101`; содержит базу `main` с Chat Gateway, общую историю диалога, общий prompt, Faster-Whisper STT и Qwen3-TTS.
- Аватарная основа PR #539, Android module audit #541, manifest refresh #557 и Chat Gateway #553 уже слиты в `main`.
- DevAgent: https://github.com/denisa141-wq/AutoMindAI-DevAgent. PR #98 (изолированный Candidate Snapshot/Patch Verifier) слит; Linux и Windows проверки прошли.

## Проверенное состояние Backend
- Speech Gateway: Faster-Whisper STT и Qwen3-TTS endpoints с bearer authentication.
- Memory Gateway: PostgreSQL как источник истины, Qdrant как векторный индекс, transactional outbox, reconciliation и dead-letter диагностика.
- Chat Gateway: защищённый OpenAI Chat Completions-compatible proxy `/v1/chat/completions`; upstream URL/model/API key остаются на сервере, Android использует отдельный bearer token. HTTPS upstream, redirects отключены, ограничены размер запроса, tokens, response и timeout; upstream errors очищаются.
- Для Android существующий FailoverChatClient совместим с `/chat/completions`: cloud base URL должен указывать на публичный HTTPS `/v1`, cloud API-key поле — на отдельный gateway bearer token.
- Sentence Transformers загружается лениво при embedding inference, а не при импорте Memory Gateway.
- Gateway-контейнер non-root; Compose ограничивает порт loopback, root filesystem read-only, capabilities удалены.

## Состояние Android и APK
| Направление | Статус | Подтверждённое состояние | Оставшаяся проверка |
|---|---|---|---|
| Android APK | Собирается локально | `:app:assembleDebug` успешно; CMake/NDK собрал arm64-v8a и x86_64; debug APK 34 MB, APK Signature v2, SHA-256 `5ff4762446c83ae3050f637c0f22ad334ea66ea863fda6af8b823e7f08736eeb` | GitHub CI точного head PR #558, затем smoke на физическом телефоне |
| Android unit tests | Пройдены локально | 204/204, без failures/errors/skipped | GitHub CI на актуальном head |
| Android instrumentation APK | Собран | `:app:assembleDebugAndroidTest` успешно | Фактический запуск на устройстве не завершён: TCG AVD нестабилен, PackageManager пропадает, установка APK падает `freeStorage`/`Broken pipe`; тестовые методы не запускались |
| Android lint | Пройден | `:app:lintDebug` BUILD SUCCESSFUL, 0 errors / 153 warnings (102 SetTextI18n, 36 UseKtx, остальные dependency/target/resource notices) | Устранить постепенно; это warnings, не ошибки сборки |
| Python suite | Пройдены | 744 passed + 128 subtests; включает voice resources, backup, avatar prompt и network pairing contracts | GitHub CI на актуальном head |
| Текстовый чат | В интеграции | `AutoMindAiSystemPrompt.GENERAL` общий для cloud failover и локального Qwen3; JNI prompt согласован; `ConversationHistoryStore` сохраняет до 200 последних пар сообщений; Chat Gateway уже в `main` | Реальный provider key/endpoint и live ответы на устройстве |
| Голос / STT | В интеграции | AudioRecord PCM16LE mono 16 kHz, VAD endpointing, Faster-Whisper HTTPS gateway; Android SpeechRecognizer — fallback | Микрофон, gateway URL/token/TLS и полный сценарий на телефоне |
| Голос / TTS | В интеграции | Qwen3-TTS HTTPS gateway и Android TextToSpeech fallback; сетевой синтез отменяется при остановке | Реальное воспроизведение и fallback на устройстве |
| 2D аватар | Частично готов | Общий presentation state; Canvas rig с выражениями, gaze, blink и viseme-подсказками | Визуальный smoke test и синхронизация по реальному аудио |
| 3D MHR / Filament | Частично готов | Shared presentation channels, reviewed morph mapping; renderer учитывает lifecycle и power policy | Физический GPU; production phoneme/viseme timestamps ещё не подключены |
| Bevy | Экспериментальный | Контракт 72 коэффициентов согласован с Android/MHR | Live Android → Bevy transport не реализован |
| Chat WebSocket | Отдельная PR #549 | Android WSS auth и bounded reconnect | Нет совместимого production WebSocket endpoint / identity adapter; не включать в live path до серверной реализации |
| Background voice | Draft PR #559 | Отдельный foreground service для фонового микрофона | Проверить разрешения, уведомление Stop, lifecycle и исключить двух владельцев AudioRecord |
| DevAgent | Основной PR слит | Candidate Snapshot/Patch Verifier в GitHub main; Linux/Windows CI для PR #98 успешны | Проверка end-to-end на актуальном runtime |

## Сквозной голосовой сценарий
1. Пользователь включает голосовой режим и даёт разрешение на микрофон.
2. Android AudioRecord захватывает mono PCM16LE 16 kHz; VAD завершает фразу после 1,1 секунды тишины, длительность записи ограничена 30 секундами.
3. При настроенном HTTPS Speech Gateway PCM отправляется как WAV в Faster-Whisper `/v1/audio/transcriptions`; иначе используется Android SpeechRecognizer.
4. Распознанный текст передаётся существующему AI pipeline с общим русскоязычным контекстом.
5. Ответ озвучивается через Qwen3-TTS gateway; при недоступности используется Android TextToSpeech.
6. После завершения озвучивания voice loop начинает следующее прослушивание.
7. Остановка voice mode или Activity отменяет текущую запись/сетевую операцию.

## Backend test evidence
- Speech Gateway: 9 passed.
- Memory Gateway: 34 passed.
- Chat Gateway: 22 passed.
- Всего: 65/65 локальных mock-contract тестов; эти результаты не подтверждают реальные provider credentials, модель или deployment.
- Production PostgreSQL/Qdrant/provider endpoint, публичный TLS reverse proxy, secrets и модельные веса на DSW host не подтверждены.

## Backup и Android strings
- Добавлены русские Android string resources для voice status/errors с форматными placeholders.
- `allowBackup=false` сохранён. Android 12+ `dataExtractionRules` и legacy `fullBackupContent` исключают root/file/database/sharedpref/external.

## Ограничения / незавершённое
- Физический телефон, микрофон, динамик, визуальные 2D/3D аватары и live STT → AI → TTS пока не проверены end-to-end.
- Speech/Chat Gateway требуют production HTTPS endpoint, bearer tokens, доступных моделей и внешних credentials; production deployment не подтверждён.
- Chat Gateway HTTP path — non-streaming request/response; WebSocket chat backend не реализован.
- Jaw morph/speech envelope не является точной фонемной синхронизацией; production alignment timestamps отсутствуют.
- Bevy preview не имеет live Android voice transport.
- Termalin доступен как DSW build host, но не подтверждён как production runtime. Старые серверные checkout с локальными изменениями оставлены нетронутыми.
- Автомобильная диагностика в текущем этапе не разрабатывается.

## Правила интеграции
- Не сливать PR с незавершёнными обязательными CI checks.
- Не использовать force push и не перезаписывать чужие ветки/рабочие деревья.
- Не объявлять device, gateway deployment или live runtime проверенными без фактических результатов.
