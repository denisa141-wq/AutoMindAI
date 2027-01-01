# AutoMindAI — задачи и приоритеты

Статусы: `[x]` подтверждено, `[ ]` требует выполнения или независимой проверки.

## Android / APK / ИИ
- [ ] Довести PR #558: voice + general chat + history + resources + backup rules поверх backend main; дождаться GitHub Actions exact-head и merge только после зелёных required checks.
- [ ] Проверить APK на физическом Android устройстве: микрофон, permission flow, STT → Chat Gateway → TTS, повторный цикл и stop/background lifecycle.
- [ ] Проверить сохранение ConversationHistoryStore между перезапусками, bounded prompt и удаление/очистку истории.
- [ ] Проверить 2D Canvas и 3D MHR/Filament на физическом GPU; production phoneme/viseme alignment timestamps ещё не подключены.
- [ ] Устранить lint warnings постепенно; последний локальный lint: 0 errors / 153 warnings.
- [ ] Проверить Android WSS PR #549 только после появления совместимого backend endpoint и identity/revocation adapter.
- [ ] Проверить draft PR #559 background voice: permissions, foreground notification Stop, microphone ownership и lifecycle.

## Backend / ИИ
- [x] Speech Gateway: Faster-Whisper STT и Qwen3-TTS endpoint contracts.
- [x] Memory Gateway: PostgreSQL/Qdrant/outbox/reconciliation contracts.
- [x] Chat Gateway PR #553 слит в main: OpenAI-compatible proxy, server-side provider secrets, отдельный Android bearer token и bounded upstream.
- [ ] Проверить Chat Gateway с реальным OpenAI-compatible provider и тестовым ключом, не помещая ключ в Git.
- [ ] Развернуть PostgreSQL и Qdrant на подтверждённом сервере; проверить миграции, outbox, backup/restore.
- [ ] Развернуть Speech Gateway на совместимом hardware; проверить реальные Whisper STT и Qwen3-TTS inference.
- [ ] Подключить Android к публичным HTTPS endpoints и выполнить end-to-end тест текста/голоса.
- [ ] Настроить TLS reverse proxy, отдельные secrets, monitoring, auto-restart и проверку восстановления.

## DevAgent
- [x] Candidate Snapshot/Patch Verifier интегрирован PR #98; Linux/Windows CI прошли.
- [ ] Выполнить end-to-end DevAgent workflow на актуальном runtime и проверить safe patch pipeline.

## Общие ограничения
- [ ] Connected instrumentation остаётся непроверенным: Termalin TCG AVD не завершает стабильный boot, PackageManager install падает; нужен hosted emulator или физическое устройство.
- Автомобильную диагностику не включать в текущий этап.
