# AutoMindAI — текущее состояние проекта

Обновлено: 2027-01-02 после merge PR #615 и синхронизации Termalin.

## Актуальное состояние — 2027-01-02

- GitHub main и серверный main синхронизированы на commit 81c3c7eab4b20677e8ada97ddbec827df6ec67ac; код PR #615 находится в ancestor a432d50ba4f58a900db6ae4ab5da83b758249a90.
- PR #615 merged: единая детерминированная ambient gaze policy для Android 2D Canvas и 3D Filament MHR; явный gaze имеет приоритет; первый пакет activity idle корректно запускает 3D timer. Последующие main commits 81c3c7e обновили только проектную документацию.
- PR #614 и #616/#617 закрыты как superseded. Дополнительные открытые PR: #618 (smoothstep blink easing) и #619 (refresh устаревших Python source contracts); оба ожидают GitHub checks.
- Android emulator instrumentation для PR #615: success. Qt build: Ubuntu и Windows success. Основной AutoMindAI CI run 53334385746 ранее был в очереди; проверить актуальные статусы после фиксации test contracts.
- Чистая сборка точного main 81c3c7e: Gradle clean + --no-build-cache + verifyDebugApkBuild — BUILD SUCCESSFUL; Android unit tests 276 passed, 0 failures/errors/skipped; CMake arm64-v8a и x86_64; lint passed (0 errors, 49 warnings). APK 647,439,530 bytes; SHA-256 9b707e07c7479397ca9ec33344f2d6835a0dce7eac07d59dad79bac52c8a3952; zipalign, APK v2 signature, manifest identity и bundled Qwen3 model hash verified. Persistent copy: /mnt/workspace/AutoMindAI-builds/2027-01-02/AutoMindAI-0.4.1+81c3c7eab4b2-1758.apk. Version 0.4.1+81c3c7eab4b2, versionCode 1758. Signer — Android Debug certificate, не production release.
- Avatar contract suite: 17/17 passed. Полный root suite: 949 passed + 128 subtests; FILE_MANIFEST current и git diff --check passed.
- DevAgent GitHub main c1c75e6516046f865b2cd1c94b178012dda8708d has green Ubuntu/Windows CI. Server clone /mnt/workspace/AutoMindAI-projects/AutoMindAI-DevAgent remains at local main 7e2f036, 3 commits ahead of stale cached origin/main faebcac; local commits preserved in backup/devagent-server-main-7e2f036-20270102.
- DevAgent local Stage46 enqueue retry implementation is weaker than GitHub main because it does not compare the not_before timestamp; GitHub main has the stronger check and already contains unique test_temp_directory isolation. Local test-isolation commits are superseded; nothing was force-pushed or overwritten.
- DevAgent server git fetch is blocked because the HTTPS remote has no credentials; SSH fetch is blocked by unverified GitHub host key. Keep the local backup until authenticated synchronization is available.
- Полный root pytest на точном main после обновления устаревших source contracts: 949 passed, 128 subtests passed за 46.46 s. Повторные build-script fixtures используют fake curl и test-only model metadata, поэтому не скачивают pinned 639 MB GGUF; runtime-код не менялся ради тестов.
- DevAgent GitHub main c1c75e6516046f865b2cd1c94b178012dda8708d has green Ubuntu/Windows CI. Server clone /mnt/workspace/AutoMindAI-projects/AutoMindAI-DevAgent remains at local main 7e2f036, 3 commits ahead of stale cached origin/main faebcac; local commits preserved in backup/devagent-server-main-7e2f036-20270102.
- DevAgent local Stage46 enqueue retry implementation is weaker than GitHub main because it does not compare the not_before timestamp; GitHub main has the stronger check and already contains unique test_temp_directory isolation. Local test-isolation commits are superseded; nothing was force-pushed or overwritten.
- DevAgent server git fetch is blocked because the HTTPS remote has no credentials; SSH fetch is blocked by unverified GitHub host key. Keep the local backup until authenticated synchronization is available.
- Android APK workflow допускает validation-only debug build без AUTOMINDAI_ANDROID_SIGNING_JSON; public Release остаётся отключён без стабильного signer. Локальный debug APK не публикуется как production APK.
- PR #618 (head d419a7f) добавляет smoothstep blink easing; локально 276 Android tests и lint прошли, GitHub checks pending. Физическая проверка Filament/GPU и визуальной симметрии на физическом Android остаётся pending. Emulator instrumentation не заменяет GPU-проверку на устройстве.
- Чистый серверный main worktree: /tmp/automindai-main-build-81c3; исходные параллельные PR worktree сохранены без переключения/удаления. Bundle резервной копии refs: /mnt/data/automindai-backups/pre-pr615-sync-20270102.bundle, SHA-256 4483b5c882a0bfb2fbfc6a014306edf43f575be9cf9802d7c8d769ab0307b393.

## Историческое интеграционное состояние — 2027-01-02

- GitHub main до последних PR: d2d59eceb1049f53217ebe484aa4b1ff1a506f88.
- PR #570 merged: 37be72a659b9ca72b1a534bc95f5f7aa7b2f393c. Он включает Android foreground voice service, Chat Gateway, encrypted chat history и исправление connected MainActivity smoke test.
- PR #574 merged: a2f530b2666c4a1965429a54680ccceff326542a. В main подключён PCM/WAV RMS mouth envelope для Qwen3-TTS, 2D portrait и Filament MHR jaw shape_69.
- Совместная локальная проверка на main: Android JUnit 230/230; clean Gradle unit/APK/lint/AndroidTest APK BUILD SUCCESSFUL; native CMake arm64-v8a и x86_64; lint 0 errors/154 warnings; Python 895 passed, 2 warnings, 128 subtests; Gateway 65/65.
- Debug APK: 34,851,779 bytes; SHA-256 2f6cc42bf8e54a8086c042ac969d5c0ab2d88fe154969de4698b5e3f9b2cf726; zipalign и APK Signature Scheme v2 verified. Это debug candidate, не production release.
- Combined connectedDebugAndroidTest повторно не завершился из-за PackageManager hang в software TCG AVD до установки тестового APK. На PR #570 отдельный smoke/service instrumentation прошёл 10/10. Не считать текущий combined повтор успешным.
- Открытые runtime-задачи: физический GPU/Filament, физическое Android устройство, microphone/STT/TTS E2E, live provider, screen-off/interruption, phoneme/viseme lip-sync и true streaming TTS.

## GitHub

- Репозиторий: https://github.com/denisa141-wq/AutoMindAI
- Текущий main: 81c3c7eab4b20677e8ada97ddbec827df6ec67ac; PR #570, #574, #577, #611 и #615 merged.
- DevAgent: https://github.com/denisa141-wq/AutoMindAI-DevAgent
- DevAgent PR #100 (loopback-only local model proposal pipeline) merged into its main branch: `c1c75e6516046f865b2cd1c94b178012dda8708d`; Linux and Windows CI checks succeeded.
- Основной PR: [#570 — Android voice, encrypted chat history and Chat Gateway](https://github.com/denisa141-wq/AutoMindAI/pull/570).
  - Code head: `ada66980f8b795f036b80f4d1dc8d0f3017cb4db` (`fix/android-voice-chat-gateway-combined-20270101`); base main: `1cbaabd1b96be543f9706ea369c0a07f28afa998`.
  - Foreground Activity и background Service используют общую ProcessMicrophoneReleaseGate: во время handoff gate удерживается закрытым; успешный release callback открывает его, неподтверждённый release оставляет процесс fail-closed. Faster-Whisper PCM capture отменяется при Activity.onStop() и ждёт AudioRecord.release().
  - ResultReceiver обновляет process gate до проверки isFinishing/isDestroyed. Поздний callback после уничтожения Activity не оставляет gate в RELEASING.
  - Commit `3cd23e2` исправил устаревший source-contract для `microphoneReleased`. Commit `ada6698` исправил connected smoke test: вместо ненадёжного `Instrumentation.ActivityMonitor` используется `ActivityLifecycleMonitorRegistry` с `CountDownLatch`, ожиданием CREATED/STARTED/RESUMED до 90 секунд и гарантированным удалением callback в finally.
  - Локальная проверка точного head на Termalin: Python 895 passed, 2 warnings, 128 subtests; 34/34 Android/chat/voice source contracts; Speech/Memory/Chat Gateway suites 9/9 + 34/34 + 22/22 = 65/65.
  - Android validation: 221/221 JUnit, 0 failures/errors/skipped; `:app:testDebugUnitTest :app:assembleDebug :app:lintDebug` — BUILD SUCCESSFUL; native CMake build arm64-v8a и x86_64; lint 0 errors, 154 warnings.
  - Connected instrumentation на Android 15/API 35 Google APIs AVD (x86_64, software TCG, без KVM): `:app:connectedDebugAndroidTest` — BUILD SUCCESSFUL; **10 тестов, 0 failures, 0 errors, 0 skipped**. Прошли `BackgroundVoiceServiceManifestTest`, `MainActivitySmokeTest` и 8 `KnowledgeNoteDeleteTransactionTest`; smoke test занял 74.320 сек. Это эмуляторная проверка, не физический аудио тест.
  - Debug APK: 34,851,763 bytes; SHA-256 `c26675a9c3e9718a20c16596f3d50a677f1ad19c79917923cb1a6ef2a1b82943`; zipalign и APK Signature Scheme v2 verified. Это debug candidate, не production release.
  - FILE_MANIFEST current; `git diff --check` passed.
  - Для предыдущей PR-ревизии GitHub создал девять workflow (Qt, MHR FBX, Training Engine, Legacy inventory, Server Gateway, Avatar contract, Android APK, Android instrumentation, AutoMindAI CI); на момент локальной проверки runner не был назначен. После commit `ada6698` проверки нужно сверить для нового head; локальные Python/Gradle/instrumentation проверки зелёные.
  - PR #574 merged в main коммитом a2f530b2666c4a1965429a54680ccceff326542a; физический GPU/runtime test остаётся отдельной задачей.
  - PR #565 содержит отдельную функцию WSS bearer-auth/reconnect, не включённую в PR #570; не закрывать как дубликат до отдельной интеграции.
  - PR #570 merged в main коммитом 37be72a659b9ca72b1a534bc95f5f7aa7b2f393c; его Python, Android unit/build/lint и connected instrumentation прошли. Физический microphone/audio E2E остаётся отдельным блокером.

## Android APK

### Текущий main

- Package: `com.automindai`, version 0.4.0.
- Android unit tests: 198 passed.
- `:app:assembleDebug` и `:app:assembleDebugAndroidTest`: BUILD SUCCESSFUL.
- Debug APK: 34,790,798 bytes.
- SHA-256: `17f48d18ba1534bbddab665649ffce17183b759ef4715523092bc4d4050be738`.
- APK Signature v2 и zipalign проверены.
- Lint: 0 errors, 159 warnings.
- Для основного `main` instrumentation ранее не выполнялся. PR #570 теперь прошёл локальный connected instrumentation 10/10 на Android 15/API 35 TCG AVD; main не изменён.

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

- GitHub DevAgent main: c1c75e6516046f865b2cd1c94b178012dda8708d; Ubuntu and Windows CI succeeded.
- Server local main: 7e2f0366788fc4e1a301d991fb2008ecea8ce907, preserved by backup branch backup/devagent-server-main-7e2f036-20270102; CMake/CTest 26/26 passed.
- DevAgent local CMake Debug build completed with GCC 11.4/CMake 3.22.1; CTest 26/26 passed.
- GitHub fetch from server remains blocked by missing HTTPS credentials / unverified SSH host key. Local Stage46/test-isolation commits are superseded by stronger or equivalent GitHub main code; do not force-push them.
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
- Исторические первые попытки connectedDebugAndroidTest на AVD падали/задерживались из-за PackageManager и ActivityMonitor под TCG. Причина smoke-test была подтверждена: ActivityMonitor не возвращал MainActivity, хотя AndroidX LifecycleMonitor видел PRE_ON_CREATE, а Activity позже переходила в RESUMED. После commit `ada6698` тест переведён на ActivityLifecycleMonitorRegistry. Повторный запуск `:app:connectedDebugAndroidTest` на Android 15/API 35 Google APIs AVD прошёл: **10/10, 0 failures/errors/skipped**, BUILD SUCCESSFUL.
- Connected instrumentation теперь успешно проверяет MainActivity UI и service manifest; это не заменяет физический аудио E2E. Live gateway/provider inference, реальный микрофон STT/TTS, screen-off, voice interruption и физический GPU/lip-sync остаются непроверенными.

## Следующие действия

1. Выполнить физические Android voice/audio, Filament GPU и live-provider E2E проверки для уже слитых модулей.
2. После merge установить APK на физическое устройство и проверить microphone/STT/TTS, экран-off и аудио прерывания.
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


## Актуальная синхронизация Android и GitHub — PR #577 (2027-01-01)

- GitHub main на момент синхронизации: `3b0265e7311f41827376a5d8f07202931847b98b`. Актуальная рабочая ветка Android: PR #577, `fix/android-local-voice-memory-20270102`, head `fec766f311817282471c5edeaa52661c6ba9a07a`.
- Рабочее дерево Termalin и GitHub PR #577 проверены по одинаковому Git tree SHA: `4904ebdec7c1da246e3c78b6c57d885c7c3a03d7`. Серверные изменения этой ветки, которых ещё не было на GitHub, не обнаружены; более новые GitHub изменения локального чата и on-device распознавателя получены на сервер.
- Основной чат Android использует строгий локальный Qwen3 0.6B runtime и локальную SQLite-память; при недоступности модели сетевой Chat Gateway/cloud fallback не вызывается. Отдельный Chat Gateway остаётся в backend как самостоятельный API, но не является fallback основного мобильного чата.
- Голосовой ввод использует Android on-device SpeechRecognizer (API 31+, Android 12+) и требует установленного системного офлайн-пакета русского языка. Сетевой STT fallback отключён. Фоновый voice service не считается готовым к локальному Qwen runtime и остаётся закрытым/отклоняет запуск до отдельной интеграции; foreground voice path и live audio E2E требуют физической проверки.
- Исправлены загрязнённые terminal-строками EOF в трёх Kotlin-файлах, регистрация LocalSpeechRecognition в FILE_MANIFEST, lint NewApi guard для API 31 и resource-строки статусов локального распознавания.
- Проверка точного дерева PR #577 на Termalin: Android JUnit **230/230**; root Python **895 passed, 2 warnings, 128 subtests**; Gradle clean/test/assembleDebug/assembleDebugAndroidTest/lintDebug — BUILD SUCCESSFUL; native ABI arm64-v8a и x86_64 собраны; lint **0 errors / 11 warnings**; FILE_MANIFEST и Android/Qt theme parity passed.
- Debug APK: **35,176,558 bytes**, SHA-256 `bfffb534eee9963a06d8ea30b74a7f16ef361ff1caf83f60a4ca04dd008d70f1`; zipalign и APK Signature Scheme v2 verified. Это debug candidate, не release.
- Android instrumentation APK упакован, но финальная версия PR #577 не прошла подтверждённый физический/эмуляторный instrumentation run. GitHub Actions на head `fec766f` при последней проверке оставались queued/pending; PR #577 открыт и merge не выполнялся.
- Backup Git bundle перед синхронизацией: `/mnt/data/automindai-backups/pre-sync-20270102.bundle`, SHA-256 `5ef84e2ac582bfc656529cecf9d669d2125558ec66e7775c3c778b39afe6c71c`. Исходные checkout, резервные .bak-файлы и прочие ветки сохранены.

## 2027-01-02 — Разработка 2D/3D аватаров: естественный взгляд

- В отдельной ветке feature/android-avatar-natural-gaze-20270102 начата следующая итерация 2D/3D мимики.
- Добавлена общая детерминированная политика микросаккад взгляда для idle/listening/thinking; explicit gaze и речь имеют приоритет.
- 2D Expressive применяет смещение к обоим зрачкам; Filament MHR направляет те же значения в проверенные MHR eye morph channels 14–21.
- Амплитуды ограничены ±0,13 X и ±0,07 Y; движения не используют random/network/thread.
- Локальная сборка и unit tests для этой итерации ещё выполняются/ожидают проверки; физический GPU/runtime не заявляется как проверенный.


## 2027-01-02 — Итог проверки естественного взгляда и Android APK pipeline

- Ветка feature/android-avatar-natural-gaze-fix-20270102 основана на актуальном main (be1cd201ebd277483364a46107062aac1d3b6b3c).
- Исправлен стартовый таймер активности Filament и унифицировано разрешение явного/процедурного gaze в 2D и 3D.
- Android unit tests: 276 passed, 0 failures/errors/skipped. Avatar contract checks: 16 passed. Android build contract: 11 passed.
- :app:clean :app:testDebugUnitTest :app:lintDebug :app:assembleDebug завершилось успешно. Lint: 49 предупреждений, 0 ошибок.
- Debug APK: SHA-256 09701e9240c6a969c79e520d1535814e458ce8825d69c192c22572d52eccc8cd; apksigner v2 и zipalign проверены. APK подписан локальным Android Debug сертификатом, это validation build, не release.
- Workflow Android APK обновлён: без AUTOMINDAI_ANDROID_SIGNING_JSON собирается validation-only APK и загружается как Actions artifact; публичная GitHub Release публикация пропускается. Секрет не обходится, стабильный release signing по-прежнему fail-closed.
- Проверка на физическом Android GPU и визуальная оценка симметрии глаз остаются pending.
