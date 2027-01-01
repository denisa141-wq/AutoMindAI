# AutoMindAI — фоновое голосовое общение Android

## Архитектура
Фоновый голос работает через BackgroundVoiceConversationService типа microphone с постоянным системным уведомлением и явной кнопкой остановки. Сервис закрыт от внешних приложений (exported=false) и запускается только по действию пользователя из видимой Activity после проверки RECORD_AUDIO/POST_NOTIFICATIONS и наличия настроенного AI provider.

## Единое хранение истории и маршрутизация AI
Фоновый режим использует тот же EncryptedAiSettings и Chat Gateway failover, что и основной экран. История сохраняется через Android Keystore AES-GCM; отдельная plaintext SQLite-база для фонового сервиса не создаётся. Приоритет маршрута: локальный provider → authenticated Chat Gateway → configured direct cloud fallback.

## Владение микрофоном
- В один момент запись принадлежит только одному компоненту: background service либо foreground capture/SpeechRecognizer.
- При переключении background → foreground MainActivity передаёт ResultReceiver в ACTION_STOP.
- Сервис останавливает активный SpeechRecognizer и вызывает AndroidPcmAudioRecorder.cancel(callback).
- Для активного SpeechRecognizer ожидается callback отмены/завершения; direct PCM capture дополнительно ждёт callback после AudioRecord.release().
- Только когда требуемые release-сигналы получены, service очищает running state и отправляет RESULT_MICROPHONE_RELEASED.
- Если SpeechRecognizer не подтверждает остановку за 2,5 секунды, service отправляет RESULT_MICROPHONE_RELEASE_FAILED; Activity не запускает новый microphone client.
- При начале handoff общая process-scoped ProcessMicrophoneReleaseGate блокирует новые захваты до получения callback подтверждения. Она переживает пересоздание Activity; при успешном освобождении gate открывается, при тайм-ауте/ошибке остаётся заблокированной до перезапуска процесса.
- ResultReceiver фонового сервиса обновляет process gate до проверки Activity lifecycle. Поэтому callback, пришедший после уничтожения Activity, всё равно открывает gate после подтверждённого release либо оставляет её в BLOCKED при ошибке.
- Foreground Faster-Whisper PCM capture отменяется при Activity.onStop(); gate остаётся закрытым до callback, который выполняется только после AudioRecord.release(). Это исключает повторное открытие микрофона поверх capture из уходящей в фон Activity.
- Это fail-closed handoff; автоматическое предположение об освобождении микрофона не используется.

При переключении foreground → background Activity отменяет/уничтожает SpeechRecognizer или ждёт callback от PCM recorder до запуска сервиса. Активная отдельная Faster-Whisper запись должна быть остановлена пользователем; второй recorder не запускается параллельно.

## Разрешения и жизненный цикл
- RECORD_AUDIO, FOREGROUND_SERVICE, FOREGROUND_SERVICE_MICROPHONE; POST_NOTIFICATIONS запрашивается на Android 13+.
- Service type microphone, exported=false, START_NOT_STICKY.
- После перезапуска процесса фоновый захват не восстанавливается автоматически: пользователь должен явно начать новую сессию.
- Уведомление остаётся видимым, пока сервис не подтвердил освобождение микрофона.

## Тестирование
- Unit tests проверяют одноразовое выполнение release callbacks и устойчивость к ошибке отдельного callback.
- Python contract tests проверяют stop acknowledgement, двустороннюю передачу микрофона, encrypted history, Gateway route и Manifest.
- Release gate: isolated AVD + физический Android — start/stop, экран погашен, возврат к foreground, передача микрофона в обоих направлениях, STOP из уведомления, потеря сети и permission revocation.
- До прохождения connected instrumentation и device acceptance функция считается candidate, а не release-ready.
