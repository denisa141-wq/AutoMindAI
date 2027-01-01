# AutoMindAI — задачи и приоритеты

## Backend / ИИ

- [x] Добавить отдельный CI workflow для серверных gateway.
- [x] Убрать обязательную загрузку Sentence Transformers при импорте Memory Gateway.
- [x] Реализовать Chat Gateway с серверным хранением upstream API key.
- [x] Добавить тесты авторизации, валидации, проксирования, лимитов, ошибок и timeout.
- [x] Опубликовать Chat Gateway PR #553; дождаться результатов GitHub Actions.
- [ ] Проверить Chat Gateway с реальным OpenAI-compatible provider и тестовым ключом, не помещая ключ в Git.
- [ ] Развернуть PostgreSQL и Qdrant на подтверждённом сервере, проверить миграции, outbox и backup/restore.
- [ ] Развернуть Speech Gateway на совместимом hardware; проверить реальные Whisper STT и Qwen3-TTS inference.
- [ ] Подключить Android к публичным HTTPS endpoints и выполнить end-to-end тест текста/голоса.

## Android / аватары

- [ ] Сверить текущие GitHub CI APK и avatar-contract результаты после завершения workflow.
- [ ] Проверить полный сценарий: микрофон → STT → Chat Gateway → TTS → playback → lip sync.
- [ ] Проверить 2D и 3D avatar lifecycle и синхронизацию речи.

## Безопасность и эксплуатация

- [ ] Подготовить TLS reverse proxy и отдельные секреты для каждого gateway.
- [ ] Настроить мониторинг, автоперезапуск, резервное копирование и проверку восстановления.
- [ ] Не включать автомобильную диагностику до отдельного решения о возобновлении этого направления.


## Android APK / Chat / Voice / Avatar — 2027-01-01

- [x] Слить базу Android voice/avatar foundation (#539) и сохранить существующие 2D/3D модули.
- [x] Собрать Debug APK и Android instrumentation APK на Termalin.
- [x] Пройти 211 Android unit tests без failures/errors.
- [x] Пройти Python avatar contracts 16/16, FILE_MANIFEST check и git diff check.
- [x] Установить debug и instrumentation APK на Android API 35 AVD; открыть MainActivity через monkey smoke test.
- [x] Подготовить PR #558 с общей интеграцией chat/foreground voice/history поверх main.
- [x] Подготовить Draft PR #563 с microphone foreground service, notification Stop/Open, SpeechRecognizer/Faster-Whisper STT и Qwen3-TTS/Android TTS output.
- [ ] Дождаться green GitHub Actions для актуальных SHA #558/#563.
- [ ] Успешно выполнить Android connected instrumentation на физическом устройстве или изолированном AVD с KVM; текущий TCG AVD возвращает `shortMsg=Process crashed`.
- [ ] Проверить реальный cloud provider, локальный OpenAI-compatible server и embedded GGUF/Qwen inference на устройстве.
- [ ] Проверить microphone permission, speech recognition, playback, Qwen3-TTS и Android TTS на физическом устройстве.
- [ ] Выполнить background service test: сворачивание Activity, постоянное уведомление, Stop action, повторный запуск, Android 13/14/15 restrictions и battery saver.
- [ ] Проверить сохранение/восстановление SQLite после force-stop/process death и retention до 200 обменов на устройстве.
- [ ] Проверить фактическую работу 2D/3D аватаров и синхронизацию речи; не считать тестовый jaw morph завершённым phoneme-level lip-sync.
- [ ] Не включать автомобильную диагностику в текущий этап.
