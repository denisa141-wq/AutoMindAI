# Android: интеграция ИИ, голоса и 3D-аватара

Дата аудита: 2026-12-27.

## Что уже подключено в Android

- Диалог: встроенная GGUF-модель через JNI при прохождении политики памяти; затем OpenAI-compatible локальный сервер; облачный HTTPS backend — только как резерв при наличии ключа.
- Голосовой ввод: Android SpeechRecognizer, русский язык, явный запрос RECORD_AUDIO.
- Голосовой вывод: Android TextToSpeech с выбором доступного офлайн-голоса ru.
- Эмоции: локальный ограниченный текстовый анализатор с восемью каналами.
- Память знаний: локальные заметки в приватной SQLite-базе, поиск по словам.
- Речевой протокол: кодек speech.started / speech.visemes / speech.ended; фактические viseme-тайминги от Android TextToSpeech не выдаются за точные.

## Режимы 2D и 3D на Android

- **2D:** доступны три режима: фотографический портрет с четырёхкадровой speaking strip, отдельный Canvas vector face с живыми gaze/blink/brow/cheek/mouth каналами и заранее записанный GIF. Векторная мимика управляется общим AvatarPresentationState; это самостоятельный стилизованный 2D-режим, не deformation исходной фотографии.
- **3D:** основной мобильный рендерер — Filament `MhrAvatar3DView`, который загружает `avatar/mhr_mobile_lod3.glb` из APK. Аудит экспорта подтверждает 126 костей, 117 MHR morph targets и отдельную eye assembly, прикреплённую к `l_eye`/`r_eye`.
- 2D-портрет остаётся видимым до подтверждения успешной загрузки GLB и готовности Filament. Ошибка загрузки, нехватка памяти или неподдерживаемая графика сохраняют 2D fallback. Флаг `avatar3DAvailable` означает наличие встроенного backend/asset в APK; готовность загруженной модели проверяется отдельно и асинхронно.
- Аппаратный допуск MHR LOD3 выполняется только при GLES 3+, RAM не менее 7168 MB, доступной RAM не менее 3072 MB, CPU не менее 8 логических ядер, выключенном Battery Saver и нормальном thermal state. При неизвестном/повышенном thermal state, нехватке ресурсов или неподдерживаемой графике остаётся 2D-портрет; уже созданный Filament renderer освобождается.
- `mhr_mobile_lod6.glb` сохранён как экспериментальный body-only preview: в нём нет отдельных глазных assembly. Он не выбирается как полноценный мобильный аватар и не должен подменять 2D fallback. LOD3 содержит eye assembly, привязанные к `l_eye`/`r_eye`, но Android runtime пока не вращает эти eye bones и не управляет pupil dilation.
- Политика `reduceAnimationRate` применяется обоими рендерерами: 2D speaking strip снижается с 8 до 4 кадров/с, Filament — с 30 до 15 render calls/с при энергосбережении или тепловом ограничении.
- Android Filament принимает общий AvatarPresentationState и применяет 72 MHR expression coefficients к shape_45..shape_116: проверенные каналы включают blink, gaze по парам обоих глаз, brow/cheek, jaw, smile/frown и ограниченные viseme presets. Это authored preset mapping, а не полноценное blending всех 72 каналов. Реальные viseme timestamps/alignment и точная синхронизация губ пока не подключены.
- Bevy — отдельный экспериментальный preview screen; он не заменяет основной Filament renderer. UE5.6/MetaHuman companion также не является Android renderer.

### PCM audio-driven mouth movement (2027-01-01)

- PcmWavEnvelope разбирает RIFF/WAVE PCM integer 8/16/24/32-bit и IEEE float32, проверяет границы чанков/длительность/частоту/каналы и рассчитывает RMS по 20-ms окнам.
- Qwen3-TTS WAV envelope выбирается по MediaPlayer.currentPosition во время реального playback и обновляет общий mouthOpen для 2D и Filament MHR jaw target shape_69 (coefficient 24).
- PCM callback обновляет только локальные Views; avatar relay не получает отдельные сетевые сообщения на каждом audio sample.
- Если WAV не распознан или пришёл MP3/OGG либо используется Android TextToSpeech, включается ограниченная приблизительная анимация. Это не выдаётся за phoneme/viseme alignment.
- Добавлены unit tests для тишины, уровня сигнала, stereo PCM, padding RIFF, повреждённых заголовков, временных границ и MHR jaw coefficient mapping.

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
3. UE5.6/MetaHuman Android renderer/package. UE runtime не входит в APK; мобильный Android 3D работает через отдельный Filament MHR GLB renderer. Desktop MetaHuman/UE5 остаётся companion-клиентом.
4. Faster-Whisper end-to-end: gateway требует production token verifier и conversation-orchestrator adapter; Android capture/control/transcript UI wiring и реальное устройство ещё не проверены.
5. Qwen3-TTS 1.7B: backend worker существует в desktop toolchain, но Android не подключён к его синтезу/аудиовыдаче. На Android пока используется системный TTS.
6. Точная lip-sync синхронизация и полная мобильная мимика: Android TTS сообщает текстовые диапазоны/события речи, но не гарантирует фонемы. Filament пока анимирует только тестовый jaw morph `shape_69`; мобильный клиент не отправляет `speech.visemes`, не управляет всем набором MHR face morphs и не выдаёт синтетические viseme события за реальные alignment-тайминги.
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

## Естественные микродвижения взгляда (2027-01-02)

- Для 2D Expressive и Filament MHR добавлены одинаковые детерминированные микросаккады взгляда в нейтральных состояниях idle/listening/thinking.
- Амплитуда ограничена ±0,13 по горизонтали и ±0,07 по вертикали; активные viseme/речь не получают искусственного движения глаз.
- Явный gaze из общего AvatarPresentationState имеет приоритет и не перезаписывается процедурной анимацией.
- Анимация не использует случайность, сеть или дополнительные потоки; расписание привязано к elapsed time и общему presentation state.
- Проверяются границы, воспроизводимость, activity gate и приоритет явного направления взгляда.

## Естественные микродвижения взгляда и CI (2027-01-02)

- Общий AvatarPresentationPolicy вычисляет детерминированные небольшие saccades для idle/listening/thinking; explicit gaze всегда приоритетнее ambient motion.
- Android 2D Canvas и Filament MHR используют один resolver; MHR gaze записывается только в проверенные парные каналы 14–21. Для речи, interrupted и error процедурное движение отключено.
- В MhrAvatar3DView activity timer инициализируется при первом presentation packet, а не только при смене activity.
- Android APK workflow должен разделять validation и public release: без AUTOMINDAI_ANDROID_SIGNING_JSON разрешена проверка debug APK с runner signing, но публикация GitHub Release пропускается. Если secret задан, он валидируется и стабильный signer обязателен.
- Физическая проверка естественности взгляда, Filament GPU и полного voice E2E остаётся обязательной перед выпуском.

- Filament запускает activityStartedNanos при первом setPresentationState, даже если начальное activity уже idle; это не оставляет процедурный gaze на нулевой фазе.
- Общие resolveGazeX/resolveGazeY сначала сохраняют ненулевой валидный явный gaze, а иначе используют локальную детерминированную микродвижущую анимацию.
