# AutoMindAI — текущее состояние проекта

Обновлено: 2027-01-02 после merge PR #630 и добавления full offline APK artifact upload в PR #621. Актуальная GitHub main: `020230cf08b15080fe346d17695f67103f0db662`.

## Актуальное состояние — 2027-01-02

- PR #622 merged в main коммитом `e39106df99301782645bac003f4df503c8bc1432`. Серверная синхронизированная worktree `/mnt/data/automindai-server-sync-20270102` имеет тот же Git tree SHA `16da750d8f4a220ec53374039fcd18e80f67f8e5`; `FILE_MANIFEST.txt` проверен.
- PR #621 открыт, base main `020230cf`; актуальный head `55cd0d5f24bcff72339690fb009a12e55273a27d`. На текущем head integrated local validation: root Python 954 passed / 128 subtests, focused background voice/APK/model-bundle contracts 15 passed, Android JUnit 283 passed; Kotlin/Java compile, assembleDebug, lintDebug и CMake arm64-v8a/x86_64 успешны. Full-bundle run #81 (`53362072446`) ещё pending. Предыдущий run #59 `53353111285` проверил APK 720,481,815 bytes со встроенным Qwen GGUF 639,446,688 bytes и SHA-256 `9465e63a22add5354d9bb4b99e90117043c7124007664907259bd16d043bb031`, но artifact endpoint вернул 0 artifacts. Текущий workflow использует `actions/upload-artifact@v7` и загружает в flat artifact `AutoMindAI-Android-offline-${github.sha}` APK `app-debug.apk`, `AutoMindAI-offline-apk.sha256` и `AutoMindAI-offline-apk-build-info.txt`; metadata содержит source revision, APK/model hashes/sizes и пометку `Debug-signed; not release-signed`. Retention 14 дней, compression 0, fail-closed. До success run #81 и проверки artifact endpoint downloadable APK не объявлять готовым.
- PR #623 merged в main коммитом `32c0ea8a176b393566093b530c0694d68c54041c`. Добавляет срок действия одобрения paper orders и отклоняет просроченную симуляцию. Только Paper Trading; live execution не добавлен.
- PR #624 merged в main коммитом `d0315901cd44964f3dbbb30933eed22cb636b7f9`. После merge на новом Termalin host создана отдельная чистая worktree `/mnt/data/automindai-main-d031-20270102`; После PR #630 worktree fast-forward обновлена до `020230cf08b15080fe346d17695f67103f0db662`; tree SHA совпадает с GitHub main (`05f73d8ce67b6ebf60cb3442f7cc8315d2e4ac3c`). `FILE_MANIFEST.txt` current; Training Engine tests 100 passed; Speech Gateway tests 14 passed; Ruff F checks passed; compileall и git diff --check passed.
- PR #622 — документация DevAgent — уже merged. PR #619, #625 и #626 закрыты без merge; их тестовые и Android изменения были консолидированы в PR #621. PR #627 и #628 закрыты как дубли PR #621.
- PR #630 merged в main коммитом `020230cf08b15080fe346d17695f67103f0db662`. FlashAttention 2 — необязательная оптимизация и включается только на CUDA compute capability 8.x/9.x (Ampere/Ada/Hopper); при отсутствии CUDA, неподдерживаемой архитектуре, ошибке capability probe или импорта используется стандартный PyTorch attention. Speech Gateway tests 14/14; Ruff, compileall, manifest и diff-check прошли; GitHub CI PR #630 зелёный.
- Device Gateway PR #631 (OAuth2 introspection) открыт и stacked на PR #621 base commit `c61d1f2`; Qt CI выявил Python interpreter mismatch: install-qt-action переключал PATH на Python 3.15 после установки httpx. PR #631 фиксирует CMake Python3_EXECUTABLE на Python 3.12 с установленными зависимостями; добавлен regression contract, локально 16 tests + 5 subtests passed. GitHub CI head ожидает runners.
- Device Gateway PR #632 (SQLite anti-replay persistence) открыт и stacked на #631; текущий head mergeable. PR #633 (Gateway handshake identity, exact Origin allowlist, frame/payload limits и idempotency binding) stacked на #632; GitHub сейчас показывает mergeable=false, поэтому требуется разрешить/обновить его base перед merge. CI для новых heads ожидает runners.
- PR #639 открыт поверх PR #633 head `ad23b82`, актуальный head `8c9c39c38a41506bf10193b29deb6cf0fbe03703`: sequence ограничен signed 64-bit во входном envelope, in-memory и SQLite; JSON schemas явно задают maximum `9223372036854775807`; Android parser отвергает overflow-числа вместо потенциального lossy `getLong/optLong` coercion; C++/Kotlin/Python regressions добавлены. Device Gateway Python tests 45 passed + 5 subtests; CTest 5/5; root Python 986 passed, 1 warning, 133 subtests; Ruff, compileall, FILE_MANIFEST и diff-check прошли. Android JUnit для новых Kotlin regressions и GitHub CI ещё pending; merge gated.
- Production Device Gateway ещё не готов: внешний pairing/identity issuer и TLS cert/key не настроены; Android durable outbox, offline queue, E2E encryption, desktop peer clients и multi-install tests остаются отсутствующими.
- Интегрированная локальная ветка PR #621 + main 020230: полный root Python suite **954 passed, 128 subtests passed**; отдельная актуальная PR #639 branch после cross-language sequence hardening: **986 passed, 1 warning, 133 subtests**; Android JUnit **283/283**, 0 failures/errors/skipped; `:app:assembleDebug` и `:app:lintDebug` successful; CMake arm64-v8a/x86_64 successful. Lint: 40 non-fatal findings (36 SetTextI18n, 3 UnusedResources, 1 UseKtx), 0 errors.
- Объединённая проверка Python contracts для предложенных Android/build/memory исправлений: 949 passed, 2 warnings, 128 subtests passed. Android: 277 unit tests passed, 0 failures/errors/skipped; `assembleDebug` и `lintDebug` завершились успешно. Последний локальный lint: 44 warnings, 0 errors.
- Debug APK exact GitHub head `bb47868573b1ac90006c748b63c65ca22552ee78`: 35,262,002 bytes; SHA-256 `ccd5c2a32dd26a3856e687e2b89b16474e90ca66d6418809b9f9914cff539e7c`; versionCode 1767, versionName `0.4.1+bb47868573b1`; manifest source SHA exact, APK Signature Scheme v2 and zipalign verified. APK без GGUF, debug key, не production release.
- Embedded DevAgent CTest: 29 passed, 2 skipped, 0 failures из 31 теста. Standalone DevAgent GitHub main `c1c75e6516046f865b2cd1c94b178012dda8708d`: Linux и Windows CI успешны. Отдельная серверная копия standalone DevAgent отстаёт/расходится с GitHub; три локальных коммита сохранены, но не отправлялись, поскольку GitHub main уже содержит более новые изменения, а серверный Git fetch заблокирован отсутствующими credentials. Не перезаписывать эту копию вслепую.
- Chat/Speech/Memory Gateway на проверенном Termalin не запущены; Docker/Podman отсутствуют, сервисные порты не слушают. У Speech Gateway есть FastAPI код, requirements и ручная venv-инструкция, но отсутствуют Dockerfile/Compose/systemd deployment unit. Production deployment, persistent storage, TLS, backups и live inference не подтверждены.
- Физическая проверка Android (GPU/Filament, микрофон, локальный STT/TTS, cold start, process death, screen-off, thermal throttling) заблокирована: на Termalin нет adb и KVM. Эмуляторные и unit tests не заменяют этот этап.
- Автомобильная диагностика в текущем этапе не разрабатывается.

## Приоритеты

1. Дождаться зелёного полного CI PR #621 на актуальном head 55cd0d5, включая повторную сборку full APK с Qwen GGUF и upload artifact; затем merge и server fast-forward.
2. Дождаться full-bundle CI #81 PR #621, скачать artifact `AutoMindAI-Android-offline-${github.sha}` и проверить `AutoMindAI-offline-apk.sha256` + metadata; AM-035 закрывать только после проверки SHA-256.
3. Завершить stacked Device Gateway PR #631/#632/#633 и follow-up #639: OAuth introspection, persistent anti-replay, handshake identity/origin validation и sequence bounds; исправить mergeability/CI и только затем рассматривать production deployment.
4. Развернуть Chat/Speech/Memory/Device Gateway с TLS, persistent storage, health checks и backup/restore.
5. Провести физический Android E2E для локального чата, STT/TTS и 2D/3D аватаров.
6. Закрыть DevAgent production sandbox/systemd/least-privilege gates; затем продолжить token streaming и cancellation для JNI inference.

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
- Текущий main на момент исторической записи: `8bc289b75aa372b07212275d0246d29554f9b91a`; актуальный main см. в начале документа.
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

- Embedded DevAgent в `denisa141-wq/AutoMindAI`: актуальная проверенная база `main` — `8bc289b75aa372b07212275d0246d29554f9b91a`.
- На точном embedded `main` выполнена чистая CMake Release configure/build с `AUTOMINDAI_DEVAGENT_ENABLE_LOCAL_LLM=ON`: PASS. CTest: 31 тест зарегистрирован, 30 PASS, 1 SKIP; пропущен только Landlock-only executor test, поскольку ядро Termalin 5.10 возвращает `ENOSYS` для `landlock_create_ruleset`.
- Дополнительно подготовлен root-owned immutable GCC 11.4 x86_64 chroot toolchain; положительный `automindai_build_test_engine_tests` через ChrootSeccomp прошёл. Это root-run validation, не подтверждение запуска fallback из непривилегированного systemd unit.
- Standalone `denisa141-wq/AutoMindAI-DevAgent`: PR #100 (local-model proposal/candidate verification integration) merged; push workflow C++ CI run `53175640033` завершился success на commit `c1c75e6516046f865b2cd1c94b178012dda8708d`.
- Embedded и standalone остаются разными реализациями; каталоги не синхронизировать копированием. В текущем Termalin окружении нет аутентифицированного Git remote для private standalone (`git ls-remote` запросил credentials), поэтому локальная сборка standalone не выполнялась.
- Оставшиеся gates: узкий read-only GitHub adapter, безопасный привилегированный helper для production ChrootSeccomp/systemd, Windows Service lifecycle и длительный fault/soak test. Source mutation и merge остаются отдельными approval-gated действиями.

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
