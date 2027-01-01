# AutoMindAI — текущее состояние проекта

Обновлено: 2027-01-01 по фактическим проверкам GitHub и Termalin. Статусы сборки не означают, что приложение проверено на физическом Android.

## GitHub

- Репозиторий: https://github.com/denisa141-wq/AutoMindAI
- Текущий main: `145621291cc6023e3d6ff956c79f3822ad2f0271` (последний docs-only commit после PR #571); последний code baseline: `d736704474254f7e5e61681dd522dc291bc64c6e`.
- DevAgent: https://github.com/denisa141-wq/AutoMindAI-DevAgent
- DevAgent PR #100 (loopback-only local model proposal pipeline) merged into its main branch: `c1c75e6516046f865b2cd1c94b178012dda8708d`; Linux and Windows CI checks succeeded.
- Основной PR: [#570 — Android voice, encrypted chat history and Chat Gateway](https://github.com/denisa141-wq/AutoMindAI/pull/570).
  - Head: fix/android-voice-chat-gateway-combined-20270101 — process-scoped microphone fail-closed latch и обновлённые release contracts.
  - Foreground Activity и background Service используют общую ProcessMicrophoneReleaseGate: во время handoff gate удерживается закрытым, успешный callback открывает его, неподтверждённый release оставляет процесс fail-closed. Faster-Whisper PCM capture отменяется при уходе Activity в фон и ждёт AudioRecord.release().
  - ResultReceiver фонового сервиса обновляет process gate до проверки isFinishing/isDestroyed: поздний успешный callback после уничтожения Activity снимает RELEASING, а отказ переводит gate в BLOCKED.
  - Base: main; GitHub reports mergeable=true. Checks for this exact head are queued/pending; do not merge until required checks finish successfully.
  - Base: main; mergeable=true.
  - На head `91d2fb5`: AutoMindAI CI run 5161, Server Gateway Tests run 29, Android APK run 333, Android instrumentation run 286 и остальные обязательные workflow — queued. Merge не выполнять до завершения обязательных checks.
  - Не сливать до успешных обязательных CI.
- PR #564 и #569 закрыты без слияния как superseded PR #570.
- PR #560 закрыт без слияния; его voice/backup fixes включены в #570.
- PR #567 закрыт как дубликат; его DPO test isolation включён в #570.
- PR #547 закрыт без слияния; PR #571 с PROJECT_STATE/TASKS/CHANGELOG успешно слит commit `e726a23`.
- Автомобильная диагностика не входит в текущий план.
- Аудит локальной ветки `integration/android-mhr3d-bevy-on-main-20270101`: она отставала от origin/main на 42 commits и имела 3 локальных commits. После переноса на актуальный main исходный код совпал с main; единственным отличием был generated Bevy `.so` размером 83,133,904 bytes. Артефакт оставлен вне Git: `.gitignore` и CI workflow уже предусматривают сборку из Rust source. Новая PR для дублирующих исходных изменений не требуется.

## Android APK

### Текущий main

- Package: `com.automindai`, version 0.4.0.
- Android unit tests: 198 passed.
- `:app:assembleDebug` и `:app:assembleDebugAndroidTest`: BUILD SUCCESSFUL.
- Debug APK: 34,790,798 bytes.
- SHA-256: `17f48d18ba1534bbddab665649ffce17183b759ef4715523092bc4d4050be738`.
- APK Signature v2 и zipalign проверены.
- Lint: 0 errors, 159 warnings.
- Instrumentation APK собран, но connected instrumentation не выполнен.

### Повторная локальная проверка Termalin (debug candidate, не release)

- `:app:testDebugUnitTest --rerun-tasks`: 172 passed, 0 failures/errors/skipped (36 XML suites).
- `:app:assembleDebug`: BUILD SUCCESSFUL.
- Debug APK из локального integration checkout: 119,553,160 bytes; SHA-256 `c6b0c99d7ed38cf9a30f2cc9967023103064717f7f2931ff7f915271ecdceef1`. Этот APK содержит экспериментальную Bevy AArch64 native library и не является production release.
- `:app:lintDebug`: BUILD SUCCESSFUL; 146 warnings, 0 errors.
- Root Python suite в этом Termalin environment не запускался: `pytest` отсутствует. GitHub CI для PR #570 остаётся queued.

### Кандидат PR #570

- Android unit tests: 207 passed, 0 failures.
- Root Python suite: 888 passed, 1 warning, 128 subtests.
- `:app:assembleDebug`, `:app:assembleDebugAndroidTest`, `verifyAndPublishDebugApkArtifact`: BUILD SUCCESSFUL.
- Lint: 0 errors, 141 warnings.
- Candidate APK: 34,819,199 bytes.
- SHA-256: `303c74764212382abbb0e77fdf7bfee0890dcf9b7dab70a430aa2867aac309bd`.
- Signature v2 и zipalign проверены; artifact registry помечает точный head PR #570 как current/validated.
- Это debug candidate, не production release.

### Background voice microphone handoff

- Foreground → background and background → foreground handoff use a release barrier for active Android SpeechRecognizer and direct AudioRecord capture.
- When Android SpeechRecognizer is actively listening, stop waits for its cancellation/result callback before destroying it. Direct PCM capture waits for AudioRecord.release().
- If SpeechRecognizer does not confirm stop within 2.5 seconds, the service returns RESULT_MICROPHONE_RELEASE_FAILED; MainActivity does not start another microphone client.
- Added four MicrophoneReleaseBarrier unit tests. Exact PR #570 GitHub Actions for head `68013a9` are still queued/pending; physical-device handoff tests remain required.

## Chat и AI providers

- Android сохраняет локальный inference как первый маршрут.
- PR #570 добавляет отдельный Android Chat Gateway URL и bearer token.
- Chat Gateway token хранится отдельно в Android Keystore; upstream provider API key остаётся на сервере.
- Маршрут: embedded/local inference → authenticated Chat Gateway → явно настроенный direct cloud fallback.
- Удалённый gateway требует HTTPS и версионированный путь /v1; HTTP разрешён только для loopback.
- HTTP redirects отключены, чтобы bearer token не пересылался другому host.
- Android client и Chat Gateway contract tests включены в PR #570.
- Реальный внешний provider inference не подтверждён: production gateway и credentials ещё не развёрнуты.

## Голос и аватары

- В исходниках есть Faster-Whisper STT, Qwen3-TTS/Canora/Piper adapters, voice playback и viseme timeline.
- Qwen3-TTS worker сейчас генерирует полную waveform до начала playback; это не true streaming.
- Android voice UI strings и backup rules исправляются в PR #570.
- 2D portrait fallback, Filament MHR renderer и Bevy AArch64 preview присутствуют.
- GPU rendering, микрофон, реальный audio E2E, lip-sync и UE5 companion не проверены на физическом устройстве.
- Bevy preview остаётся отдельным экспериментальным экраном, основной 3D путь — Filament.

## Backend и gateway tests

- Chat Gateway: 22/22 unit tests passed.
- Memory Gateway: 34/34 passed.
- Speech Gateway: 9/9 passed.
- `server/run_tests.py`: 65/65 passed.
- Эти suites подтверждают unit/contract behaviour, но не live deployment.
- Выполнен локальный Chat Gateway smoke test на `127.0.0.1` с dummy non-production credentials: `/health` вернул 200, авторизованный `/v1/status` — 200, неавторизованный `/v1/status` — 401. Процесс остановлен после проверки; upstream inference не выполнялся.
- Chat Gateway, Speech Gateway, Memory Gateway, PostgreSQL и Qdrant на Termalin не запущены постоянно.
- Docker отсутствует; реальная авторизация, TLS reverse proxy, upstream provider и DB runtime требуют отдельной deployment проверки.

## DevAgent

- GitHub DevAgent main: последний проверенный commit `009d58c030d7c174cbc8d7dab34b10d5bad65a20`; C++ CI run 545 — success.
- Локальный checkout на Termalin: HEAD `7e2f036`; branch показывает 3 commits ahead относительно stale origin/main. Актуальный GitHub main — `009d58c030d7c174cbc8d7dab34b10d5bad65a20`; ancestry/content comparison требуется до переноса.
- Локальная CMake build прошла, CTest 26/26 passed.
- Не переносить локальные commits целиком без сравнения с текущим GitHub main.
- Issue #54 описывает безопасный read-only Rust Evolution audit; source mutation остаётся gated.

## Termalin и сохранность

- Host: `dsw-612782-c6746645-m66vg`, Ubuntu 22.04, Singapore.
- JDK 17, Android SDK 37, NDK 27.2.12479018 и CMake 3.22.1 установлены.
- Cargo, Docker и Podman отсутствуют; KVM нет, TCG emulator не завершил boot. systemd не является PID 1, поэтому `systemctl` не может управлять сервисами; Termalin connector при этом доступен.
- Физическое Android-устройство не подключено.
- Основной checkout: `/home/admin/workspace/AutoMindAI-projects/AutoMindAI`.
  - Последний локальный HEAD на момент аудита: `8946dc53`.
  - Отставание от origin/main: 63 commits.
  - 13 modified tracked files и 14 untracked entries сохранены.
  - Незакоммиченные файлы не сбрасывались и не переносились автоматически.
- Snapshot patch/archive:
  - `AutoMindAI-main-8946dc5-working-tree-20270101T145500Z.patch`
  - `AutoMindAI-main-8946dc5-index-20270101T145500Z.patch`
  - `AutoMindAI-main-8946dc5-untracked-20270101T145500Z.tar.gz`
  - Working-tree patch SHA-256: `c2559c52c077c126d4580e303eec2559303d670ab3ac5fb3b96c204f1c88de63`.
  - Untracked archive SHA-256: `cc6b622d648bf057128ca3e3aca296517b7d21f8330e0ccfacf2d926edc3a864`.
- Три Git bundles созданы и прошли `git bundle verify`:
  - Main: `c6b269a646b6a6bdf4c7780037c776a7bf7bafb9b341f84665a87fedce6e1f27`.
  - MHR/Bevy integration: `40b8f0032f1cbee24523f9ab207e809b905b9e7454329549fd7a2ef2b6f48ffb`.
  - DevAgent: `1bda48efaf497a02c11f299fa74ba7e303a72cbe356ac04a453a86a28425d53b`.
- Daily backup draft создан с keep_last=7, но не активен до подтверждения владельцем: https://termal.in/account#backup-draft=03a0c2db-3216-4c5b-81cc-871ed1cae924.

## Повторная локальная проверка PR #570 — фоновый голосовой режим (2027-01-01)

- В PR #570 добавлен BackgroundVoiceConversationService: пользовательский microphone foreground service с постоянным системным уведомлением и явной кнопкой остановки; exported=false, START_NOT_STICKY.
- Добавлены permissions FOREGROUND_SERVICE, FOREGROUND_SERVICE_MICROPHONE, POST_NOTIFICATIONS; старт сервиса блокируется без RECORD_AUDIO/доступного STT/настроенного chat provider.
- Сервис использует Android SpeechRecognizer или HTTPS Faster-Whisper gateway, FailoverChatClient, зашифрованную историю EncryptedAiSettings, Qwen3-TTS либо Android TTS. Реальный внешний provider inference не проверялся.
- Перед передачей микрофона Activity и service ждут callback после AudioRecord.release(); stop acknowledgement передаётся через ResultReceiver. Добавлены unit и source-contract tests.
- Удалён дублирующий orphan-фрагмент stopVoiceConversation() в MainActivity.kt, который ломал Kotlin compile; дополнительно устранены 2 lint предупреждения в новом сервисе.
- Ветка feat/android-background-voice-on-pr570-20270101 содержит feature commit 8f53451 и merge актуального origin/main (1cbaabd), merge commit 3027cb8; конфликтов при обновлении base не было.
- Android: testDebugUnitTest, assembleDebug, lintDebug — BUILD SUCCESSFUL; 216 unit tests, 0 failures/errors/skipped; lint 0 errors, 150 warnings.
- Debug APK: 35,017,542 bytes; SHA-256 84ccf89dde319862add4eca31347963cc66c1805747576cc00a1c24adf715abf; zipalign и APK Signature Scheme v2 verified.
- Root Python suite: 892 passed, 2 warnings, 128 subtests; Android/chat/voice contract subset: 31 passed. Chat Gateway: 22/22; Speech Gateway: 9/9.
- FILE_MANIFEST.txt regenerated and python tools/update_file_manifest.py --check passed.
- connectedDebugAndroidTest на Android 35 Google APIs AVD: BackgroundVoiceServiceManifestTest прошёл, MainActivitySmokeTest завершился status -1; лог фиксирует остановку процесса PackageManager во время параллельного installPackageLI. Изолированный повтор завис из-за системных ANR. На отдельном AOSP Android 15 AVD без Google APIs установка APK завершилась NPE в PackageManagerInternal.freeStorage(). KVM отсутствует, AVD работали в TCG. Connected instrumentation в локальной среде остаётся неподтверждённым.
- Результаты unit/build/manifest не заменяют успешный MainActivitySmokeTest и реальный аудио E2E. Live gateway/provider, микрофон, экран-off, voice interruption и lip-sync остаются непроверенными.

## Следующие действия

1. Дождаться CI PR #570; не сливать до зелёных обязательных checks.
2. После merge проверить Android connected instrumentation и установить APK на физическое устройство.
3. Развернуть Chat/Speech/Memory Gateway за TLS reverse proxy с реальными credentials и проверить live inference.
4. Проверить microphone → STT → AI Gateway → TTS → playback и 2D/3D lip-sync.
5. Сверить DevAgent локальные commits с актуальным GitHub main.
6. Подтвердить Termalin backup draft.
7. Только после runtime evidence отмечать APK/chat/voice/avatar/backend production-ready.

## Правила безопасности

- Не выполнять force push, reset или очистку незакоммиченных рабочих каталогов.
- Использовать отдельные ветки и PR.
- Не считать server data автоматически новее GitHub; сравнивать commits и file contents.
- Не сливать непроверенный код.
- Не публиковать secrets, bearer tokens или provider API keys.
- Не выполнять ECU writes, firmware flashing или автомобильную диагностику на текущем этапе.
