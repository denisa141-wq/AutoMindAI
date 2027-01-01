# AutoMindAI — журнал изменений

## 2027-01-01 — Интеграция Android voice/chat/history/avatar и GitHub
- **Единый prompt:** более свежие изменения PR #555 перенесены в интеграцию: `AutoMindAiSystemPrompt.GENERAL` теперь общий для облачного failover и локального Qwen3; JNI prompt приведён к той же общей политике. Устаревший отдельный PR #542 не используется как источник окончательной версии prompt.
- **Аватар:** PR #539 слит в `main` коммитом `20fc3fa60a5c9878484359d864296c9c330cec41`; добавлена общая renderer-neutral presentation state для Canvas 2D и Filament MHR, emotion/gaze/blink/viseme inputs, сохранена lifecycle/power policy. Реальные production phoneme timestamps пока не подключены.
- **Голос:** ветка PR #546 содержит AudioRecord PCM16LE 16 kHz, VAD endpointing, Faster-Whisper HTTPS gateway, Qwen3-TTS и Android TTS fallback. Добавлено завершение/отмена одноразовой AudioRecord capture в `MainActivity.onStop()` (commit `140a8ec59c6c6a0171c09d54740a01a0c8b68d94`).
- **Текстовый чат:** PR #542 переводит локальные и облачные system prompts в общий русскоязычный режим; автомобильная диагностика не является обязательной специализацией текущего чат-режима.
- **История:** PR #543 добавляет ConversationHistoryStore и unit/instrumentation coverage.
- **Интеграция:** в изолированной временной Git-ветке локально объединены #539, #546, #542 и #543; конфликтов Git merge не возникло. `FILE_MANIFEST.txt` синхронизирован, включая новые Kotlin, test и docs files.
- **Исправление тестов:** устаревший Python avatar contract больше не требует автомобильной специализации general-chat prompts; теперь проверяется общий режим ИИ.
- **Проверки:** Android `testDebugUnitTest` 204/204 passed; `assembleDebug` и `assembleDebugAndroidTest` успешны; debug APK signature scheme v2 verified; Python avatar contract 16/16 passed; manifest check и `git diff --check` прошли. GitHub Actions для интеграционного PR ещё должны подтвердить результат; физическое устройство не проверено.
- **APK:** debug APK SHA-256 `a8dc97ae31daf378fc42cda6a880e3a4ff307639a3a789b72300451002cc34cf`; instrumentation APK SHA-256 `c798028c6a3f761d921ef3e09862aad187142273751f77edf3016038c16a040e`.

## 2027-01-01 — GitHub и DevAgent
- **Документация Android:** PR #541 слит squash-коммитом `f6e61d8f1d39a7e1a780d7a4aba082b40844fbfd` после 5 успешных CI checks.
- **DevAgent:** PR #98 слит squash-коммитом `92fca63d56e25ac5d74005bd56e8fb22027c4c78`; встроен isolated Candidate Snapshot/Patch Verifier. Ubuntu и Windows GitHub CI jobs завершились успешно.
- **Сервер:** серверные рабочие деревья с локальными изменениями и резервными копиями не перезаписывались. Подтверждённые устаревшие локальные DevAgent-коммиты не переносились поверх актуального GitHub main.

## 2027-01-01 — Непрерывный голосовой диалог Android
- **Ветка / PR:** `feat/android-faster-whisper-continuous-voice-v2-20270101`, PR #546.
- **Изменения:** AudioRecord PCM16LE 16 kHz; VAD по уровню сигнала и завершение фразы после 1,1 секунды тишины; автоматическая отправка распознанной фразы в AI pipeline; Qwen3-TTS gateway; Android TextToSpeech fallback; отмена network synthesis и microphone capture при остановке.
- **Ограничения:** реальный HTTPS gateway, модели, TLS, токен и физическое Android устройство требуют отдельной проверки. Voice HTTP flow half-duplex; точный phoneme alignment отсутствует.
