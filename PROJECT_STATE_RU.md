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


## Проверенное состояние Android APK — 2027-01-01

### GitHub
- PR #539 — база Android voice/avatar foundation и lifecycle 2D/3D — слит в main; merge commit: `20fc3fa60a5c9878484359d864296c9c330cec41`.
- PR #557 — синхронизация FILE_MANIFEST — слит.
- PR #558 — `integration/android-general-chat-voice-history-20270101`, head `64c4d6ec4cba8e2e147e44046ccc71e910a42d05`; открыт, base `main`, 106 commits ahead / 0 behind, GitHub `mergeable=true`.
- PR #563 — `feat/android-background-voice-integration-20270101`, head `38b61f49c74117c42acbe137bf39a15ee89e4d70`; открыт как Draft, base PR #558, 14 commits ahead / 0 behind, GitHub `mergeable=true`.
- GitHub Actions для актуальных SHA #558/#563 на момент проверки queued/pending; зелёное завершение CI не подтверждено. Не сливать PR до завершения required checks.

### Что включено в Android интеграцию
- Общий универсальный system prompt для cloud Chat Completions, локальной Qwen и JNI llama.cpp; автомобильная специализация исключена из текущей роли.
- Настройки cloud/local OpenAI-compatible provider и защищённое хранение credentials.
- Отдельная SQLite-история `automindai_chat_history.db`: до 200 обменов, последние два обмена используются в кратком контексте, UI-предпросмотр последних 50.
- Голосовой режим Activity и существующая основа 2D/3D avatar/lifecycle.
- PR #563 добавляет microphone foreground service с постоянным notification и Stop/Open actions; Android SpeechRecognizer ru-RU, HTTPS Faster-Whisper PCM16 fallback, Qwen3-TTS gateway и Android TextToSpeech fallback. PCM16 хранится в памяти, максимум 30 секунд; ошибки микрофона/STT ограничены пятью повторными попытками.
- Background AI использует сохранённый HTTPS cloud endpoint или loopback OpenAI-compatible local endpoint. Второй embedded llama.cpp runtime не запускается; GGUF background inference пока не реализована.

### Android проверки Termalin
- Android unit tests: 211/211, 0 failures, 0 errors.
- `:app:assembleDebug` и `:app:assembleDebugAndroidTest`: успешно.
- Native CMake/JNI: arm64-v8a и x86_64 успешно.
- Python Android/avatar contracts: 16/16.
- `FILE_MANIFEST.txt --check` и `git diff --check`: успешно.
- Debug APK SHA-256: `7764883243097c1a6e917cfae5509f2651d21b06e7f3e795a95e198b256df63f`.
- Instrumentation APK SHA-256: `e8e85d9a89cf6b51f045669807284b718646dd79fa42bb9a7f1b71f8ba070774`.
- На чистом Android API 35 AVD оба APK установлены через ADB; `monkey -p com.automindai 1` запустил `com.automindai/.MainActivity`, Activity стала top-resumed; критического исключения AutoMindAI в smoke-test logcat не найдено.

### Что ещё не прошло / не проверено
- Focused Android instrumentation `BackgroundVoiceServiceManifestTest` завершился `INSTRUMENTATION_RESULT: shortMsg=Process crashed`; полный connected suite на общем TCG AVD зависает/не завершается.
- Termalin host не имеет `/dev/kvm`; API 35 x86_64 AVD работает с `-accel off`, наблюдались ANR системных Google/IME процессов. Один AVD одновременно использовался несколькими независимыми connected-test job, поэтому package install/test были конкурентными. Connected instrumentation не считается пройденной.
- Физический телефон, микрофон, динамик, внешние cloud/local credentials, Whisper/Qwen gateway и сквозной STT → AI → TTS не тестировались.
- Встроенная GGUF-модель в фоне не поддерживается; не заявлять это как готовую возможность.

## Правила интеграции Android
- Сначала завершить проверки/ревью и слить #558, затем повторно проверить и слить #563.
- Не сливать Draft PR и PR с pending/queued required checks.
- Не объявлять device test пройденным по одному факту сборки или запуска Activity.
- Автомобильную диагностику пока не разрабатывать.
