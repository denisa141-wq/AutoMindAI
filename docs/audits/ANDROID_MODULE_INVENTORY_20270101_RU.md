# AutoMindAI Android — инвентаризация модулей и интеграций

Дата аудита: 2027-01-01  
Репозиторий: `denisa141-wq/AutoMindAI`  
Проверенная основа GitHub main: `bd1d5d12ff3761b1f46869cdbe08fcb2f1b59d41`  
Версия Android: `com.automindai` 0.4.0, versionCode 4

## 1. Резюме

Реестр Android содержит 17 пользовательских разделов:
- 1 READY — доступен основной пользовательский сценарий;
- 9 PARTIAL — часть функций реализована, полный сценарий или backend не завершён;
- 2 INTEGRATION_REQUIRED — требуется backend/транспорт/исполнитель;
- 5 PLANNED — рабочего пользовательского сценария пока нет.

Эти состояния взяты из `android/app/src/main/java/com/automindai/AndroidModuleRegistry.kt`, а не выведены только из наличия файлов. Наличие класса, протокола или теста не считается доказательством работающего сервиса.

## 2. Android-модули из реестра приложения

| Раздел | Состояние реестра | Что реально присутствует | Что ещё не подтверждено / требуется |
|---|---|---|---|
| Главная | PARTIAL | Основная оболочка, навигация и сводка состояния | Полная унификация статусов и всех пользовательских сценариев |
| Диагностика устройства | READY | Сбор аппаратных, температурных и runtime-показателей Android; политика нагрузки | Проверка поведения на конкретных физических телефонах и при длительной нагрузке |
| ECU / Flash / EEPROM | PARTIAL | Экран ECU Binary Inspector: чтение выбранных бинарных файлов, SHA-256, hex/ASCII-поиск, повторяющиеся блоки, raw U16 preview и сравнение файлов | Это read-only анализ файлов. Нет Android-подключения к ECU, чтения через OBD, записи/стирания Flash/EEPROM, проверенных карт или безопасного программирования |
| ИИ-чат | PARTIAL | Локальный llama.cpp/GGUF runtime, менеджер модели Qwen3, профиль OpenAI-compatible/Qwen4 и failover-клиент | Qwen4 выключен до явной настройки Workspace ID/API key. Текущий протокол — non-streaming text-only Chat Completions; нет vision, video, tool-call execution cycle и streaming |
| База знаний | PARTIAL | Локальная SQLite-библиотека заметок и поиск; WorkManager worker/outbox и RemoteSemanticMemoryGateway | Удалённая синхронизация требует развернутого Memory Gateway, Postgres/Qdrant, токена и проверки реальной доставки. Семантический поиск нельзя считать активным только по наличию клиента |
| Голос | PARTIAL | Android SpeechRecognizer/TextToSpeech, PCM recorder, audio ingress contract, SpeechEngineGateway и Qwen3TtsPlayback | Faster-Whisper/Qwen3-TTS backend не развёрнут. Android chat flow ещё не соединён end-to-end с записью, авторизованной аудиосессией, обновлением токена и приёмом транскрипта. WebSocket contract сам по себе не является подключённым аудиоканалом |
| 3D-аватар | PARTIAL | Filament renderer, MHR GLB LOD3/LOD6 assets, Bevy preview Activity и 2D fallback | Физический Android GPU/thermal/runtime QA не подтверждён. Текущий jaw-morph smoke test не является полной фонемной анимацией/lip-sync. Bevy preview — отдельный экран, не основной renderer |
| Хранилище телефона | PARTIAL | Экран управления файлами/папками, операции хранения, SHA-256 и backup coordinator | Сквозной пользовательский сценарий восстановления/резервирования и его проверка требуют завершения |
| Синхронизация | PARTIAL | Device identity, protocol/client/event bus/runtime, route policy и экран сетевых настроек | Production pairing, identity provider, TLS/WSS gateway, разрешения устройств, durable Android outbox и реальная синхронизация между устройствами не подтверждены |
| Настройки и подключения | PARTIAL | Настройки AI backend, model profile, защищённое хранение credentials в Android Keystore и WSS параметров | Работоспособность зависит от реально развёрнутых и авторизованных серверных endpoints |
| WinOLS / Карты | PLANNED | Раздел зарегистрирован в Android module registry | Нет рабочего редактора карт калибровок и панели осей |
| DAMOS / A2L | PLANNED | Раздел зарегистрирован | Нет Android-импорта/разбора/сопоставления DAMOS/A2L |
| Тюнинг | PLANNED | Раздел зарегистрирован | Нет завершённого workflow проверки и применения калибровок |
| Обучение ИИ | INTEGRATION_REQUIRED | В основном проекте есть learning/job scheduler/store, training gateway и отдельное дерево `training_engine` с подготовкой данных, evaluators, SFT/DPO trainers, approvals и checkpoint manager | Нет законченного Android UI/автозапуска/production handlers для всех типов задач. Наличие training engine не означает активное обучение модели или автоматическое изменение весов |
| Видео / аудио | PLANNED | Низкоуровневые аудиокомпоненты и отдельные speech services | Нет пользовательского workflow анализа видео/медиа и мультимодального vision pipeline |
| Система / ПК | INTEGRATION_REQUIRED | Часть desktop/DevAgent/device-gateway компонентов и протоколов существует в основном репозитории | Нет подтверждённого защищённого Android-контроля ПК/сервера и рабочего end-to-end peer route |
| Резервные копии | PLANNED | Есть отдельные storage/backup helper-компоненты | Полный самостоятельный Android экран резервирования и восстановления не завершён |

## 3. AI-модели

### Локальная модель телефона

- Android использует llama.cpp/ggml JNI и менеджер GGUF-модели.
- Закреплённая локальная Android-модель в актуальной документации — Qwen3 0.6B Q8_0 GGUF (около 639 MB), с проверкой полного SHA-256, контролем свободного места и атомарной установкой.
- GGUF не встраивается в APK; модель загружается отдельно. Наличие `libllama.so` и `libggml*.so` подтверждает наличие runtime, но не наличие весов и не успешный inference на конкретном телефоне.
- Остаётся обязательная проверка официального GGUF/Jinja ChatML template и inference на физическом устройстве с замером RAM, скорости и температуры.

### Qwen4 cloud

- Есть Android provider profile для Qwen4-Max / OpenAI-compatible endpoint.
- На новой установке облачный URL пуст и cloud fallback выключен по умолчанию.
- Для активации нужны действительные Workspace ID и API key выбранного региона Model Studio; секрет должен оставаться в Android Keystore.
- Реализован текущий текстовый non-streaming Chat Completions путь. Изображения/видео, Responses API, streaming и tool calling ещё не подключены в клиенте.

## 4. Автомобильная диагностика: важное разделение

В проекте есть два разных уровня:

**Android APK**
- ECU Binary Inspector — read-only анализ уже выбранного файла.
- В AndroidManifest указаны INTERNET, ACCESS_NETWORK_STATE и RECORD_AUDIO; Bluetooth permissions и Android OBD transport в manifest не обнаружены.
- Нельзя описывать текущий APK как приложение, которое уже подключается по Bluetooth к ELM327 или программирует ECU.

**Общее C++ ядро (desktop/server)**
- Есть SAE OBD-II DTC/PID decoding, supported-PID discovery, ELM327 text parser/client, serial byte channel и ISO-TP classic-CAN receive reassembler.
- ELM327 serial transport рассчитан на Windows COM/POSIX tty. Bluetooth Classic возможен через уже созданный virtual serial port; BLE GATT не реализован.
- ISO-TP компонент — receive-side reassembly. Он не посылает flow-control frames и не подключён к физическому CAN/J2534 адаптеру.
- Тесты используют fake byte channel и synthetic CAN frames; физический автомобиль/адаптер ещё не проверен.
- J2534 PassThru, ECU Flash/EEPROM write, DAMOS/A2L и WinOLS map calibration не следует считать готовыми.

Следующий автомобильный этап: Android transport adapter (Bluetooth Classic SPP и/или BLE GATT — отдельная реализация), совместимый ELM327 session, проверка supported PIDs на тестовом автомобиле и read-only E2E. J2534 логичнее проектировать как desktop/bridge capability. Любые операции записи/стирания ECU должны оставаться отдельными, запрещёнными по умолчанию и требовать независимых safety gates.

## 5. Голосовые и серверные шлюзы

- В репозитории имеются `server/speech_gateway`, `tools/android_audio_gateway.py`, Faster-Whisper worker и Qwen3-TTS setup/runtime.
- Speech Gateway документирует REST endpoints для транскрибации и синтеза. Faster-Whisper может работать CPU INT8; Qwen3-TTS 1.7B по умолчанию ожидает CUDA. CPU TTS требует отдельного разрешения и capacity testing.
- Android audio gateway требует внедрённый BearerTokenVerifier/identity provider; без него подключение fail-closed. Android MainActivity ещё не связывает capture, token refresh, аудиосессию и транскрипт с диалогом end-to-end.
- На проверенном Termalin host не обнаружены процессы AutoMindAI/DevAgent/Whisper/TTS/Uvicorn и не обнаружены слушающие порты ожидаемых speech/model endpoints. Серверный запуск не подтверждён.

## 6. Память и федерация устройств

**Memory Gateway**
- Серверный код поддерживает PostgreSQL как источник истины, Qdrant как векторный индекс, единый embedding pipeline, durable outbox/retry/dead-letter и reconcile.
- Android SQLite остаётся локальной offline-first памятью. Для синхронизации нужны развёрнутые Postgres/Qdrant, token, HTTPS reverse proxy и включённый opt-in на Android.
- В CI есть PostgreSQL 16/libpq integration, но это временный CI service, не production database на сервере.

**Device Gateway**
- Присутствуют schemas/protocol, Android federation client/runtime и FastAPI WebSocket gateway.
- Gateway требует production identity verifier и TLS certificate/key; без этих зависимостей он не должен запускаться. Pairing и обнаружение устройств сами по себе не дают доверия.
- Реальная связь Android ↔ desktop/DevAgent, offline outbox/reconciliation и fallback маршруты ещё не прошли multi-device E2E.

## 7. DevAgent, desktop и обучение

- DevAgent — отдельный C++20 процесс/репозиторий, а не Android UI module. В основном AutoMindAI также хранится embedded DevAgent source и интеграционные компоненты.
- Текущий AutoMindAI GitHub CI на проверенном main прошёл Linux/Windows сборки и тесты, PostgreSQL integration, Android debug build и GCC 11 chroot+seccomp E2E job. Это проверка CI, а не доказательство, что DevAgent установлен и работает как постоянная служба на пользовательском сервере.
- В текущем Termalin окружении не найден работающий процесс DevAgent; systemd недоступен как init в данном окружении. Production systemd privilege boundary/helper остаётся отдельным release gate.
- Desktop Qt успешно собран и проверен в GitHub Actions на Ubuntu 24.04 и Windows 2022 с Qt 6.12.1. Это companion/операторская среда, не часть APK.
- UE5.6 остаётся отдельной тяжёлой средой; наличие bridge/assets не является доказательством полного UE5 runtime E2E.
- Learning/training компоненты дают основу для задач и подготовки/оценки данных, но автоматический сбор знаний, peer-AI consultation, production job handlers, автоматическое обновление модели и автоматическое переобучение не включены.

## 8. Сборка и качество

### Проверенный GitHub main

- Commit: `bd1d5d12ff3761b1f46869cdbe08fcb2f1b59d41`.
- GitHub Actions run: [AutoMindAI CI #53141130338](https://github.com/denisa141-wq/AutoMindAI/actions/runs/53141130338) — success.
- В Android job прошли Rust source validation, сборка Bevy MHR AArch64 native library, Gradle APK build, генерация SHA-256 файлов и upload artifact.
- Android artifact: `automindai-android-debug-apk`, artifact ID `18402113459`, ZIP size 44,519,162 bytes. Это размер архива CI artifact, не размер установленного APK.
- Qt workflow [#53141130641](https://github.com/denisa141-wq/AutoMindAI/actions/runs/53141130641) — Ubuntu/Qt 6.12.1 и Windows/Qt 6.12.1 build/tests прошли.
- Avatar contract validation [#53141130383](https://github.com/denisa141-wq/AutoMindAI/actions/runs/53141130383) — success.
- MHR real FBX import/rig compatibility audit [#53141130363](https://github.com/denisa141-wq/AutoMindAI/actions/runs/53141130363) — success.

### Отдельная серверная phone-build инвентаризация

Файл `docs/audits/ANDROID_0.4.0_PHONE_RELEASE_20270101.md` описывает отдельную arm64 debug сборку из worktree/ветки `integration/android-offline-first-20270101`:
- 94,046,347 bytes;
- SHA-256 `7d35aaaf731dc5db16c594a221e1e74f3b908ecf5a8c804fa094110a0d0b1803`;
- Android unit tests 172/172, Python 862 passed + 128 subtests, Bevy Rust 6/6 в том серверном прогоне.
Этот APK и эти результаты не следует автоматически отождествлять с APK, собранным текущим GitHub main `bd1d5d12ff3761b1f46869cdbe08fcb2f1b59d41`: это отдельная ветка/worktree и отдельная сборка. Debug signature не является production/Play Store signing.

### Открытые PR

- [PR #539](https://github.com/denisa141-wq/AutoMindAI/pull/539) — avatar power/thermal policy и уточнение статуса facial animation; на момент аудита открыт, не слит.
- [PR #540](https://github.com/denisa141-wq/AutoMindAI/pull/540) — явный запуск Bevy Rust unit/asset tests до APK packaging; на момент аудита открыт, не слит.

## 9. Состояние серверных рабочих деревьев

На Termalin обнаружены несколько разных worktree. Они не являются взаимозаменяемыми:
- `/home/admin/workspace/AutoMindAI` находится на integration branch с тремя локальными commits, но отстаёт от GitHub main; сохранены неотслеживаемые backup-файлы.
- `/mnt/workspace/AutoMindAI-projects/AutoMindAI` основан на старом commit `8946dc53`, отстаёт от GitHub main и содержит незакоммиченные Android-изменения и backup-файлы.
- `/mnt/workspace/AutoMindAI-phone-build` — отдельная ветка phone-build; в ней есть незакоммиченная правка Bevy test и phone-audit файл.
- Отдельный DevAgent worktree также содержит локальную историю, которую нельзя автоматически считать равной standalone GitHub main.

Эти деревья не изменялись в ходе аудита. Особенно не следует слепо переносить старые изменения MainActivity/avatar из старого worktree: они используют прежнее описание/реализацию GIF-avatar и требуют path-level сравнения с текущим Filament MHR/Bevy main. Backup-файлы и незакоммиченные правки сохранены.

## 10. Приоритетный план завершения

### P0 — подтвердить то, что уже в APK
1. Установить APK именно с artifact текущего main на физический arm64 телефон.
2. Проверить запуск, Qwen3 model download/integrity/Jinja prompt, локальный inference, RAM, скорость, температуру и background recovery.
3. Проверить Filament MHR render, 2D fallback, Bevy preview launch, поведение при memory/thermal pressure.
4. Не закрывать runtime-gates без device evidence.

### P1 — довести полезные backend-интеграции
1. Выбрать и развернуть Speech Gateway на совместимом compute host; добавить реальный token/identity adapter; соединить Android PCM capture → STT → chat → TTS → playback с cancellation и reconnect.
2. Развернуть Memory Gateway (Postgres/Qdrant), настроить токены/TLS, включить opt-in sync и проверить upsert/delete/retry/reconcile.
3. Развернуть Device Gateway с реальным identity provider/TLS; закончить pairing, capabilities, direct peer/relay, offline queue и multi-device E2E.
4. Развести Android OBD transport и desktop J2534 bridge; начать с безопасного read-only ELM327 workflow на тестовом автомобиле.

### P2 — расширить интеллект и автономность
1. Добавить vision/image input и затем video по отдельному мультимодальному контракту.
2. Реализовать streaming и allow-listed tool calling с permission checks, confirmations, timeouts и audit trail.
3. Подключить DevAgent к Android через защищённый typed protocol; отдельно закрыть production systemd privilege boundary.
4. Довести learning handlers/evaluation/approval UI; не включать автоматическое изменение весов без отдельного quality/safety gate.
5. Реализовать отдельные DAMOS/A2L, WinOLS/maps, tuning и backup/restore workflows.

## 11. Вывод

Android 0.4.0 уже содержит локальный AI runtime, память SQLite, native speech fallback, ECU file inspector, hardware/thermal diagnostics, security/settings primitives и MHR/Filament/Bevy avatar components. Однако это не означает, что все серверные сервисы развёрнуты или что физическая диагностика автомобиля уже работает из телефона.

Самые большие реальные пробелы: физический OBD/ELM327 Android transport; завершённый голосовой E2E; действующий semantic memory service; production identity/pairing/device gateway; vision/streaming/tool calling; подтверждённый physical-device QA и безопасное production-развёртывание DevAgent.
