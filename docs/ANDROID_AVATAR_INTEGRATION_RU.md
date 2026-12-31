# Android: интеграция ИИ, голоса и 3D-аватара

Дата аудита: 2026-12-27.

## Что уже подключено в Android

- Диалог: встроенная GGUF-модель через JNI при прохождении политики памяти; затем OpenAI-compatible локальный сервер; облачный HTTPS backend — только как резерв при наличии ключа.
- Голосовой ввод: Android SpeechRecognizer, русский язык, явный запрос RECORD_AUDIO.
- Голосовой вывод: Android TextToSpeech с выбором доступного офлайн-голоса ru.
- Эмоции: локальный ограниченный текстовый анализатор с восемью каналами.
- Память знаний: локальные заметки в приватной SQLite-базе, поиск по словам.
- Речевой протокол: кодек speech.started / speech.visemes / speech.ended; фактические viseme-тайминги от Android TextToSpeech не выдаются за точные.

## Реализовано в мобильном клиенте на этом этапе

- AvatarRelayClient использует только WSS/TLS и bearer-токен в HTTP Upgrade header.
- Токен хранится отдельно от ключа языковой модели, зашифрован Android Keystore (AES-GCM).
- Клиент ожидает серверный avatar.session.ready с protocol=1 и проверенным session_id.
- Исходящие события имеют protocol, session_id и монотонный sequence.
- avatar.state передаёт allowlist activity и все восемь числовых emotion channels в диапазоне [0,1].
- speech.started / speech.ended отправляются по событиям Android TTS.
- Выделение sequence и постановка пакета в WebSocket выполняются атомарно под одним lock; параллельные обновления состояния и речи не могут поменять порядок отправки.
- Android-кодек принимает общий набор из 22 viseme identifiers, включая семь русских артикуляционных групп, и отклоняет интервалы, которые выходят за границы протокола, расположены не по порядку или перекрываются. Это совместимость сериализатора; Android не отправляет синтетические phoneme/viseme тайминги без реального alignment.
- Сообщения ограничены 64 КиБ; неизвестные типы и неверные ответы сервера закрывают соединение.
- При отключении сессия и счётчик очищаются. Прямое подключение к локальному UE5 Companion запрещено архитектурой.

## Контракт мобильного relay

WebSocket endpoint: wss://<host>/mobile/avatar/ws.

HTTP Upgrade:
- Authorization: Bearer <server-issued-token>
- X-AutoMindAI-Protocol: 1

Сервер обязан проверить токен до отправки событий и вернуть:

~~~json
{
  "type": "avatar.session.ready",
  "protocol": 1,
  "session_id": "server-issued-session"
}
~~~

Клиент отправляет события в формате общего протокола:

~~~json
{
  "protocol": 1,
  "type": "avatar.state",
  "session_id": "server-issued-session",
  "sequence": 1,
  "payload": {
    "activity": "thinking",
    "emotion": {
      "joy": 0.0, "sadness": 0.0, "surprise": 0.0, "empathy": 0.0,
      "interest": 0.0, "fatigue": 0.0, "motivation": 0.0, "curiosity": 0.0
    }
  }
}
~~~

Разрешённые activity: idle, listening, thinking, speaking, interrupted, error.
Разрешённые ответы сервера: avatar.session.ready, avatar.error, avatar.session.closed, avatar.pong.

## Что ещё не подключено и не должно считаться готовым

1. Серверный mobile avatar relay и production identity-provider. Пока relay не развёрнут и не выдан токен, реального соединения с аватаром нет.
2. Адаптер relay -> desktop Qt host -> локальный UE5 Companion. Он должен сохранять loopback-only listener, аутентификацию и направление событий. Нельзя открывать UE5 companion напрямую в LAN/Internet.
3. UE5.6 Android renderer/package. Текущая MetaHuman/UE5 реализация остаётся отдельным companion-клиентом; Android APK не содержит UE runtime или готовую 3D-модель.
4. Faster-Whisper end-to-end: gateway требует production token verifier и conversation-orchestrator adapter; Android capture/control/transcript UI wiring и реальное устройство ещё не проверены.
5. Qwen3-TTS 1.7B: backend worker существует в desktop toolchain, но Android не подключён к его синтезу/аудиовыдаче. На Android пока используется системный TTS.
6. Точная lip-sync синхронизация: Android TTS сообщает текстовые диапазоны/события речи, но не гарантирует фонемы. Поэтому мобильный клиент пока не отправляет speech.visemes; разрешённый общий кодек готов к реальным alignment-таймингам, но выдуманные viseme события запрещены.
7. Семантическая память и серверная синхронизация Android knowledge пока не реализованы.

## Обязательные ограничения

- Локальная обработка — приоритет; облако не включается автоматически.
- Не отправлять ECU-файлы, дампы, персональную память или диагностические данные в облако без отдельного действия пользователя.
- Микрофон активируется только после разрешения Android и явного действия.
- Avatar relay принимает только presentation events. Никаких shell, файловых, ECU или arbitrary tool команд.
- Не менять скелет, анатомию, Skin Weights, FBX или MetaHuman assets в рамках Android transport-интеграции.

## Проверки

- Unit tests должны проверять сериализацию, границы emotion channels, токен, session id и TLS-only endpoint.
- Gradle unit tests и APK сборка выполняются последовательно (--max-workers=1) на сервере с ограниченной RAM.
- UE5.6 Editor Runtime, mobile UE packaging, физический Android runtime и end-to-end relay проверяются отдельно на соответствующем оборудовании/сервере.