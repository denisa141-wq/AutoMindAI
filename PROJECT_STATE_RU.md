# AutoMindAI — текущее состояние проекта

Дата обновления: 2027-01-01

## Репозиторий и ревизии
- GitHub: https://github.com/denisa141-wq/AutoMindAI
- Основная ветка на момент аудита: `main` — `ff4bd5a3443d76258ffea607772d4c38f5b8461e` (база PR #539).
- Базовая ветка Android-интеграции: `fix/avatar-profile-lifecycle-and-docs-20270101` — `9e49efff98822ad30ba2773473dc2c38f310038f`.
- Рабочая ветка: `feat/android-faster-whisper-continuous-voice-v2-20270101`.
- PR: https://github.com/denisa141-wq/AutoMindAI/pull/546
- Последний проверенный коммит рабочей ветки: `0dd0fdd047060e970e320ccb14af53ba215a5c82`.

## Текущий статус
| Направление | Статус | Подтверждённое состояние | Следующий шаг |
|---|---|---|---|
| Android APK | На проверке | Изменён MainActivity и AudioRecord pipeline | Запустить Android Gradle unit tests и assembleDebug |
| Текстовый чат | Частично готов | Существующий локальный/облачный AI pipeline вызывается после STT | Проверить ответы на устройстве |
| Голос / STT | В работе | AudioRecord PCM16LE 16 кГц, VAD endpointing, HTTPS Faster-Whisper | Проверить на устройстве и реальном gateway |
| Голос / TTS | В работе | Qwen3-TTS HTTP gateway, Android TTS fallback, отмена сетевого синтеза | Проверить реальный звук и fallback |
| WebSocket | Требует отдельной работы | ChatSocketClient использует WSS, но без bearer auth и авто-reconnect; voice HTTP flow от него не зависит | Согласовать серверный auth contract и reconnect |
| Аватар | Частично готов | 2D реагирует на speaking; 3D использует тестовый jaw morph | Подключить реальные viseme/alignment тайминги |
| Backend Speech Gateway | Исходники есть | Faster-Whisper и Qwen3-TTS endpoints с bearer auth | Проверить deployed service, модели и TLS |
| GitHub | Доступен | PR #546 открыт, mergeable | Проверить CI и ревью |
| Termalin | Offline | Сервер зарегистрирован, Connector недоступен при проверке | Повторить проверку после запуска Connector |

## Сквозной голосовой сценарий
При сохранённых HTTPS Speech Gateway URL и bearer token:
1. Android AudioRecord захватывает mono PCM16LE 16 кГц.
2. VAD завершает фразу после 1,1 секунды тишины после обнаруженной речи; максимальный захват ограничен 30 секундами.
3. SpeechEngineGateway упаковывает PCM в WAV и вызывает Faster-Whisper `POST /v1/audio/transcriptions`.
4. Распознанный текст автоматически отправляется через существующий AI pipeline.
5. Ответ передаётся в Qwen3-TTS `POST /v1/audio/speech`; при ошибке используется Android TextToSpeech.
6. После завершения воспроизведения приложение начинает новый цикл прослушивания.
7. Остановка голосового режима отменяет запись, текущий HTTP STT запрос и синтез TTS.

## Ограничения и непроверенные пункты
- GitHub Actions для последнего head запущены и ожидают выполнения: Android APK, Android instrumentation, AutoMindAI CI и Qt build. Успешный результат пока не получен.
- Реальный тест требует работающего HTTPS gateway, bearer token, загруженных Faster-Whisper/Qwen3-TTS моделей и физического Android устройства.
- HTTP Speech Gateway — half-duplex request/response, не streaming realtime.
- Точная фонемная синхронизация губ не реализована: 3D jaw morph остаётся тестовым.
- Отдельный authenticated audio WebSocket backend требует production BearerTokenVerifier/session provisioning и не подключён к этому Android flow.
- Автомобильная диагностика в этой работе не изменялась.

## Правила
Не объявлять модуль готовым без фактических CI и device/runtime проверок. Изменения интегрировать через отдельную ветку и PR, не перезаписывать чужие изменения.
