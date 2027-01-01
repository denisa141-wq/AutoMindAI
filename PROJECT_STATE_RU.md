# AutoMindAI — текущее состояние проекта

Дата обновления: 2027-01-01

## Репозитории и текущие ревизии
- Основной репозиторий: https://github.com/denisa141-wq/AutoMindAI
- База `main` для Android-интеграции после объединения manifest PR #557: `c9ddc7a65b6f7d60dd529f7198ac0906c879c47c`.
- Интеграционный PR: [#558 — voice, general chat and persistent history](https://github.com/denisa141-wq/AutoMindAI/pull/558). Ветка обновляется поверх нового `main`; слияние в `main` разрешено только после CI.
- Аватарная основа PR #539 уже в `main`; Android module inventory PR #541 и обновление manifest PR #557 слиты.
- DevAgent: https://github.com/denisa141-wq/AutoMindAI-DevAgent. PR #98 (изолированный Candidate Snapshot/Patch Verifier) слит; Linux и Windows проверки прошли.
- Chat Gateway: PR #553 — отдельная backend-интеграция; 65 локальных mock-contract тестов прошли, GitHub CI ещё требуется.

## Состояние модулей
| Направление | Статус | Подтверждённое состояние | Оставшаяся проверка |
|---|---|---|---|
| Android APK | Собирается локально | `:app:assembleDebug` успешно для интеграционного дерева; debug APK подписан, CMake/NDK собрал arm64-v8a и x86_64 | Повтор GitHub CI на актуальном head; smoke на физическом телефоне |
| Android unit tests | Пройдены локально | 204/204, без failures/errors/skipped | GitHub CI на актуальном head |
| Android instrumentation APK | Собран | `:app:assembleDebugAndroidTest` успешно | Фактический запуск на эмуляторе остановился при первом старте AVD: PackageManager ещё не поднялся, установка APK закончилась системной ошибкой `freeStorage`; тестовые assertions не запускались |
| Python avatar contract | Пройдены | 16/16; обновлённый тест проверяет единый general prompt для cloud/local и отсутствие автомобильной специализации | Повтор GitHub CI |
| Текстовый чат | В интеграции | `AutoMindAiSystemPrompt.GENERAL` общий для cloud failover и локального Qwen3; JNI prompt согласован; `ConversationHistoryStore` сохраняет последние 200 обменов | Проверить живые ответы, повторное открытие приложения и реальную конфигурацию Chat Gateway |
| Голос / STT | В интеграции | AudioRecord PCM16LE mono 16 kHz, VAD endpointing, Faster-Whisper HTTPS gateway; Android SpeechRecognizer остаётся резервом | Реальный gateway, TLS, token, разрешения микрофона и полный сценарий на телефоне |
| Голос / TTS | В интеграции | Qwen3-TTS HTTPS gateway и Android TextToSpeech fallback; сетевой синтез отменяется при остановке | Проверить воспроизведение и fallback на устройстве |
| 2D аватар | Частично готов | Общий presentation state; Canvas rig с выражениями, gaze, blink и viseme-подсказками | Визуальная проверка на реальных устройствах и синхронизация по реальному аудио |
| 3D MHR / Filament | Частично готов | Shared presentation channels, reviewed morph mapping; renderer учитывает lifecycle и power policy | Проверка на физическом GPU; production phoneme/viseme timestamps ещё не подключены |
| Bevy | Экспериментальный | Контракт 72 коэффициентов согласован с Android/MHR | Live Android → Bevy transport не реализован |
| Chat WebSocket | Отдельная PR #549 | Android WSS auth и bounded reconnect; серверный chat WebSocket endpoint пока отсутствует | Не включать в production до identity/token validation и совместимого WebSocket backend |
| Background voice | Draft PR #559 | Отдельный foreground service для фонового микрофона | Проверить разрешения, уведомление Stop, lifecycle и исключить двух владельцев AudioRecord |
| Speech/Memory/Chat backend | Исходники и тесты | PR #553: Chat Gateway; три gateway suite локально прошли 9 + 34 + 22 = 65 tests | GitHub CI, production HTTPS reverse proxy, secrets, модели и runtime не подтверждены |
| DevAgent | Основной PR слит | Candidate Snapshot/Patch Verifier в GitHub main; Linux/Windows CI для PR #98 успешны | Проверка end-to-end на актуальном main/runtime |

## Сквозной голосовой сценарий
1. Пользователь включает голосовой режим и даёт разрешение на микрофон.
2. Android AudioRecord захватывает mono PCM16LE 16 kHz; VAD завершает фразу после 1,1 секунды тишины, длительность записи ограничена 30 секундами.
3. При настроенном HTTPS Speech Gateway PCM отправляется как WAV в Faster-Whisper (`/v1/audio/transcriptions`); иначе используется системный Android SpeechRecognizer.
4. Распознанный текст передаётся существующему AI pipeline с общим русскоязычным контекстом.
5. Ответ озвучивается через Qwen3-TTS gateway; при недоступности используется Android TextToSpeech.
6. После завершения озвучивания voice loop начинает следующее прослушивание.
7. Остановка voice mode или Activity отменяет текущую запись/сетевую операцию.

## Локальные проверки объединённого Android-дерева
- `:app:testDebugUnitTest`: 204/204 passed.
- `:app:assembleDebug`: BUILD SUCCESSFUL; CMake/NDK собрал `arm64-v8a` и `x86_64`; debug APK signature scheme v2 verified.
- `:app:assembleDebugAndroidTest`: BUILD SUCCESSFUL, instrumentation APK собран.
- `connectedDebugAndroidTest`: не засчитан. TCG AVD виден через ADB, но первый boot не поднял Android PackageManager; `AndroidTestRunner` не смог установить APK (`PackageManagerInternal.freeStorage` NPE). Тестовые методы фактически не запустились.
- `tests/test_android_avatar_presentation_contract.py`: 16/16 passed.
- `tools/update_file_manifest.py --check` и `git diff --check`: passed после объединения с новым `main`.
- Speech Gateway: 9 passed; Memory Gateway: 34 passed; Chat Gateway: 22 passed на mock transport в scratch checkout PR #553.

## Не подтверждено / ограничения
- Физический телефон, микрофон, динамик, визуальные 2D/3D аватары и live STT → AI → TTS пока не проверены end-to-end.
- Speech/Chat Gateway требуют production HTTPS endpoint, bearer tokens, доступных моделей и внешних credentials; production deployment не подтверждён.
- Chat Gateway HTTP path — non-streaming request/response. WebSocket chat backend не реализован.
- Jaw morph/speech envelope не является точной фонемной синхронизацией; production alignment timestamps отсутствуют.
- Bevy preview не имеет live Android voice transport.
- Termalin доступен как DSW build host, но не подтверждён как production runtime. Старые серверные checkout с локальными изменениями оставлены нетронутыми.
- Автомобильная диагностика в текущем этапе не разрабатывается.

## Правила интеграции
- Не сливать PR с незавершёнными обязательными CI checks.
- Не использовать force push и не перезаписывать чужие ветки/рабочие деревья.
- Не объявлять device, gateway deployment или live runtime проверенными без фактических результатов.
