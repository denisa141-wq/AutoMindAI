# AutoMindAI — текущее состояние проекта

Обновлено: 2027-01-02 по повторной проверке PR #570/#574 и восстановленного Termalin. Исторические результаты ниже сохраняются; актуальные состояния веток указаны в сводке.

## Текущая интеграционная сводка — 2027-01-02

- GitHub main: 1cbaabd1b96be543f9706ea369c0a07f28afa998.
- PR #570 открыт, не слит; текущий head 22cc44072e172d684270ace07ebe218516adea86. До интеграции локально проверены Android 221/221 и Python 895 passed.
- PR #574 (Draft) интегрирован в отдельной worktree поверх exact PR #570 head 22cc440. Совместная сборка выявила и исправила пропущенные callbacks Qwen3TtsPlayback в BackgroundVoiceConversationService.
- Объединённая проверка: Android 230/230; clean :app:testDebugUnitTest :app:assembleDebug :app:lintDebug --no-daemon BUILD SUCCESSFUL (63 tasks); CMake arm64-v8a + x86_64; lint 0 errors/154 warnings; Python 895 passed, 2 warnings, 128 subtests; Gateway 65/65. APK 34,851,747 bytes, SHA-256 44d7095eea6fafd5b5aa89d92550b1c6ad924d2ec6748b3017dc18988c678793; zipalign и APK Signature v2 verified.
- Документы трёх конфликтных файлов объединены; FILE_MANIFEST.txt --check и staged git diff --check проходят.
- После push PR #574 будет переведён на base branch PR #570 (stacked PR) и останется Draft до физической 3D GPU/runtime проверки. Не обходить CI и не объявлять физические device/audio проверки пройденными.
- GitHub Actions исходных heads обоих PR на последнем опросе queued/pending без назначенных runners; слияние в main пока заблокировано CI/instrumentation/device acceptance.
- Восстановленный Termalin host dsw-612912-66d667b4cf-p7q8w онлайн; проверка и интеграция выполняются в отдельной worktree. Основной checkout и резервные .bak файлы не изменялись.

Обновлено: 2027-01-01 по фактическим проверкам GitHub и Termalin. Статусы сборки не означают, что приложение проверено на физическом Android.

## GitHub

- Репозиторий: https://github.com/denisa141-wq/AutoMindAI
- Текущий main: `1cbaabd1b96be543f9706ea369c0a07f28afa998` (последний docs-only commit); последний code baseline: `d736704474254f7e5e61681dd522dc291bc64c6e`.
- DevAgent: https://github.com/denisa141-wq/AutoMindAI-DevAgent
- DevAgent PR #100 (loopback-only local model proposal pipeline) merged into its main branch: `c1c75e6516046f865b2cd1c94b178012dda8708d`; Linux and Windows CI checks succeeded.
- Основной PR: [#570 — Android voice, encrypted chat history and Chat Gateway](https://github.com/denisa141-wq/AutoMindAI/pull/570).
  - Head: `3cd23e2f41ad8c8cefb481d8d2de923a5979320a` (`fix/android-voice-chat-gateway-combined-20270101`); base main: `1cbaabd1b96be543f9706ea369c0a07f28afa998`.
  - Foreground Activity и background Service используют общую ProcessMicrophoneReleaseGate: во время handoff gate удерживается закрытым; успешный release callback открывает его, неподтверждённый release оставляет процесс fail-closed. Faster-Whisper PCM capture отменяется при Activity.onStop() и ждёт AudioRecord.release().
  - ResultReceiver обновляет process gate до проверки isFinishing/isDestroyed. Поздний callback после уничтожения Activity не оставляет gate в RELEASING.
  - Последний тестовый commit `3cd23e2` исправляет устаревший source-contract: проверяется вычисление `microphoneReleased`, а не прежняя прямая форма `if (resultCode == ...)`.
  - Локальная проверка точного head на Termalin: Python 895 passed, 2 warnings, 128 subtests; 34/34 Android/chat/voice source contracts; Speech/Memory/Chat Gateway suites 9/9 + 34/34 + 22/22 = 65/65.
  - Android exact-head validation: 221/221 JUnit, 0 failures/errors/skipped; `:app:testDebugUnitTest :app:assembleDebug :app:lintDebug` — BUILD SUCCESSFUL; native CMake build arm64-v8a и x86_64; lint 0 errors, 154 warnings.
  - Debug APK: 34,851,763 bytes; SHA-256 `c26675a9c3e9718a20c16596f3d50a677f1ad19c79917923cb1a6ef2a1b82943`; zipalign и APK Signature Scheme v2 verified. Это debug candidate, не production release.
  - FILE_MANIFEST current; `git diff --check` passed.
  - Для exact head GitHub создал девять workflow: Qt #3365, MHR FBX #1609, Training Engine #182, Legacy inventory #1315, Server Gateway #52, Avatar contract #1803, Android APK #350, Android instrumentation #303, AutoMindAI CI #5208. На момент проверки все queued/pending, runner не назначен; завершённых результатов пока нет.
  - PR #574 (`e4ec6419debceddbd51c67cf49a35e0c86590049`) переведён в Draft: PCM-driven mouth movement требует rebase поверх PR #570 и повторной проверки; физический GPU/runtime test не выполнен.
  - PR #565 содержит отдельную функцию WSS bearer-auth/reconnect, не включённую в PR #570; не закрывать как дубликат до отдельной интеграции.
  - PR #570 mergeable=true, но main не защищён branch rules. Не выполнять merge в обход pending CI и не считать instrumentation/device gate пройденным.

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
- Это историческая проверка старого Termalin checkout. На восстановленном Termalin root Python suite запущен на точном PR #570 head: 895 passed, 2 warnings, 128 subtests; GitHub Actions для текущей ревизии пока queued/pending.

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

- Активный Host: `dsw-612912-66d667b4cf-p7q8w`, Ubuntu 22.04, Singapore; Termalin Connector online.
- JDK 17, Android SDK Platform 37, Build Tools 37.0.0, NDK 27.2.12479018, CMake 3.22.1 и platform-tools установлены; локальная Android сборка exact PR #570 head прошла.
- Cargo, Docker и Podman отсутствуют; KVM нет, TCG emulator не завершил boot. systemd не является PID 1, поэтому `systemctl` не может управлять сервисами; Termalin connector при этом доступен.
- Физическое Android-устройство не подключено.
- Основной checkout: `/home/admin/workspace/AutoMindAI-projects/AutoMindAI`.
  - Последний локальный HEAD на момент аудита: `8946dc53`.
  - Отставание от origin/main: 63 commits.
  - 13 modified tracked files и 14 untracked entries сохранены.
  - Recovery snapshot: `/home/admin/workspace/backup/automindai-server-recovery-20270101T1905Z`; patch и untracked archive проверены по SHA256SUMS, архив содержит 14 entries.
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
