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
