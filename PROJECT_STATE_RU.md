# AutoMindAI — текущее состояние проекта

Дата обновления: 2027-01-01

## Репозитории и ревизии
- Android / основной проект: https://github.com/denisa141-wq/AutoMindAI
- Текущий `main` до следующего интеграционного PR: `20fc3fa60a5c9878484359d864296c9c330cec41` (PR #539 — аватарная система — уже слит).
- Документационный аудит Android: PR #541 слит коммитом `f6e61d8f1d39a7e1a780d7a4aba082b40844fbfd`.
- DevAgent: https://github.com/denisa141-wq/AutoMindAI-DevAgent; PR #98 (изолированный Candidate Snapshot/Patch Verifier) слит коммитом `92fca63d56e25ac5d74005bd56e8fb22027c4c78`.
- Локальная интеграционная ветка проверки: `integration/android-general-chat-voice-history-20270101`; локальная проверочная ветка построена из текущего `main` и пока не опубликована в GitHub.

## Подтверждённое состояние модулей
| Направление | Статус | Подтверждённое состояние | Оставшаяся проверка |
|---|---|---|---|
| Android APK | На проверке | `:app:assembleDebug` успешно; APK подписан debug-ключом, SHA-256 `a8dc97ae31daf378fc42cda6a880e3a4ff307639a3a789b72300451002cc34cf` | CI и запуск на физическом устройстве |
| Android unit tests | Пройдены локально | 204 tests, 0 failures, 0 errors, 0 skipped | Повтор в GitHub Actions для интеграционного head |
| Android instrumentation APK | Собран | `:app:assembleDebugAndroidTest` успешно; test APK SHA-256 `c798028c6a3f761d921ef3e09862aad187142273751f77edf3016038c16a040e` | Устройство/эмулятор должен быть online для фактического запуска тестов |
| Python avatar contract | Пройдены | 16/16; устаревшее требование автомобильной специализации промпта исправлено под общий режим чата | Повтор в CI |
| Текстовый чат | В интеграции | Единый `AutoMindAiSystemPrompt.GENERAL` используется облачным failover и локальным Qwen3; JNI повторяет тот же общий текст. История диалога сохраняется через ConversationHistoryStore | Проверить ответы на устройстве и сохранение между перезапусками |
| Голос / STT | В интеграции | AudioRecord PCM16LE mono 16 kHz, VAD endpointing, Faster-Whisper HTTPS gateway; Android SpeechRecognizer остаётся резервом | Реальный gateway, TLS, token и микрофон на устройстве |
| Голос / TTS | В интеграции | Qwen3-TTS HTTPS gateway и Android TextToSpeech fallback; сетевой синтез отменяется при остановке | Проверить реальное воспроизведение и fallback |
| 2D аватар | Частично готов | Общий face packet, expressive Canvas rig, gaze/blink/emotion/viseme-подсказки; фото и GIF режимы сохранены | Визуальная проверка на разных устройствах |
| 3D MHR / Filament | Частично готов | Общие presentation channels и reviewed morph mapping; frame loop следует Activity lifecycle и power policy | Проверка на физическом GPU; полноценные фонемные timestamps ещё не подключены |
| Bevy | Экспериментальный | Контракт 72 коэффициентов согласован с Android/MHR | Live Android → Bevy transport не реализован |
| Chat WebSocket | Отдельная PR | PR #549 добавляет bearer auth и ограниченное переподключение | Проверить контракт и CI до слияния |
| Background voice | Отдельная draft PR | PR #552 добавляет foreground service; это отдельный сценарий, не входит в текущую foreground-сборку | Проверить разрешения, lifecycle, CI и двойное владение микрофоном |
| Backend Speech Gateway | Исходники имеются | Faster-Whisper/Qwen3-TTS endpoints с bearer auth | Развёрнутый runtime, наличие моделей и TLS не подтверждены |
| DevAgent | Основная функция слита | Изолированный snapshot и проверка patch verifier в `main`; серверная Release сборка ранее прошла 26/26 CTest для локальной версии | Проверить обновлённый GitHub main и end-to-end DevAgent workflow |

## Сквозной голосовой сценарий
1. Пользователь включает голосовой режим и предоставляет разрешение на микрофон.
2. Android AudioRecord захватывает mono PCM16LE 16 kHz; VAD завершает фразу после 1,1 секунды тишины после обнаруженной речи, максимальная запись ограничена 30 секундами.
3. При настроенном HTTPS Speech Gateway PCM упаковывается в WAV и отправляется в Faster-Whisper (`/v1/audio/transcriptions`). Иначе используется Android SpeechRecognizer, если системный сервис доступен.
4. Распознанный текст автоматически отправляется в существующий AI pipeline с общим русскоязычным контекстом.
5. Ответ озвучивается через Qwen3-TTS gateway; при недоступности используется Android TextToSpeech.
6. После завершения озвучивания запускается следующий цикл прослушивания.
7. Остановка голосового режима или уход Activity из foreground отменяет активную запись/сетевую операцию; микрофон не должен оставаться активным.

## Локальная проверка интеграционного дерева
- Android Gradle `:app:testDebugUnitTest`: 204/204 passed.
- Android Gradle `:app:assembleDebug`: BUILD SUCCESSFUL; CMake/NDK собрал `arm64-v8a` и `x86_64`; debug APK signature scheme v2 verified.
- Android Gradle `:app:assembleDebugAndroidTest`: BUILD SUCCESSFUL; instrumentation APK собран, но тесты на подключённом устройстве не запускались.
- `tests/test_android_avatar_presentation_contract.py`: 16/16 passed.
- `python tools/update_file_manifest.py --check` и `git diff --check`: passed.
- GitHub Actions для отдельной интеграционной PR должны подтвердить те же проверки; локальный успех не подменяет CI. Более свежая prompt-реализация PR #555 перенесена вместо дублирующей ветки #542.

## Ограничения и непроверенные пункты
- Физическое Android-устройство и полный live voice loop (STT → AI → TTS) ещё не проверены.
- Результат Speech Gateway зависит от HTTPS endpoint, bearer token, загруженных моделей Faster-Whisper/Qwen3-TTS и доступности backend.
- HTTP gateway использует half-duplex request/response, а не streaming realtime.
- Синтетическая speech envelope / jaw morph не равна фонемной синхронизации: production alignment/viseme timestamps не подключены.
- Bevy preview остаётся отдельным экспериментальным рендерером; live voice-to-Bevy state transport отсутствует.
- Termalin снова доступен как DSW build host; это не подтверждает доступность production runtime. Старые рабочие деревья Termalin с незакоммиченными изменениями не изменялись.
- Автомобильная диагностика в текущем этапе не разрабатывается.

## Правила интеграции
- Не сливать PR с незавершёнными обязательными CI checks.
- Сохранять отдельные ветки и чужие рабочие деревья; не использовать force push.
- Не отмечать устройство, backend deployment или live runtime проверенными без фактических результатов.
