# AutoMindAI — журнал изменений

## 2027-01-02 — исправлен запуск полного Qwen APK при retarget PR

- GitHub Actions по умолчанию запускает pull_request workflow на opened/synchronize/reopened; событие retarget PR приходит как edited. В `.github/workflows/android-model-bundle-pr.yml` добавлен edited trigger с фильтром только для изменения base ref, чтобы не запускать скачивание 639-МБ модели при изменении title/body.
- Добавлен regression contract для model-bundle trigger. Workflow publication tests: 5/5; полный root Python suite: 951 passed, 128 subtests.
- После push изменения workflow ожидается отдельный GitHub job `Android bundled Qwen APK verification`; он должен скачать pinned GGUF (639,446,688 bytes, SHA-256 `9465e63a22add5354d9bb4b99e90117043c7124007664907259bd16d043bb031`) и проверить payload внутри APK.
- Официальная документация GitHub Actions: https://docs.github.com/en/actions/reference/workflows-and-actions/events-that-trigger-workflows.

## 2027-01-02 — Android integrated build: 279 tests, APK validation and TTS audit

- На интегрированной ветке PR #621 + PR #619 + main 4a76cf9: Android JUnit 279/279, 0 failures/errors/skipped; Kotlin/Java compile, assembleDebug, lintDebug и CMake arm64-v8a/x86_64 — BUILD SUCCESSFUL.
- Debug APK: 35,243,514 bytes; SHA-256 `f5eef9c005fb6d932b4555a8e3d2c87260f2e7ff81662d7e4134146ccf404ab8`; zipalign OK; APK Signature Scheme v2 verified. Version 0.4.1+7df988fed8d0, versionCode 1761.
- APK не содержит GGUF/Qwen model, поэтому это только validation artifact, не полноценный local-first APK и не production release. Полная упаковка pinned Qwen3 model остаётся обязательной проверкой.
- Android lint: 44 SARIF findings без error-level; основные категории — локализация строк, unused resources, deprecated APIs и подсказки обновления Filament.
- Root Python suite: 951 passed, 128 subtests. FILE_MANIFEST current, git diff --check passed.
- PR #621 current head: cc496f8372bafee435ac2d93e5cc2505dffcbb71, base PR #619 head ea79c47; mergeable. Новые GitHub CI/Qt/instrumentation checks для этого head queued/pending на момент записи.
- Физический Android, Filament GPU, audio E2E и полный model-bundled APK остаются непроверенными.

## 2027-01-02 — синхронизация PR #619/#621 с актуальным main и TTS feedback

- PR #619 синхронизирован с main `4a76cf9`; в merge commit включено исправление explicit centre gaze из PR #620, чтобы ambient micro-saccades не нарушали намеренный eye contact.
- PR #621 синхронизирован с актуальным PR #619 head `ea79c47`; его base/head mergeable. Сохранены отмена stale Qwen3-TTS запросов, bounded queue, отмена активных OkHttp calls и удаление неиспользуемого foreground gateway client.
- Добавлена локализованная обратная связь: MainActivity использует `voice_tts_not_ready`, background service показывает `qwen3_tts_unavailable` и выполняет Android TTS fallback.
- Полный Python suite интегрированной ветки: 950 passed, 128 subtests. Android unit suite: 279/279, 0 failures/errors/skipped. `FILE_MANIFEST` current, `git diff --check` passed.
- Полная локальная assembleDebug/lintDebug проверка интегрированной ветки выполняется; debug APK без Qwen GGUF не является полноценным автономным APK. Проверка полного APK с pinned model и физического Android остаётся обязательной.
- Git inventory: 82 worktrees, 154 local branches, 103 remote-tracking branches, 0 prunable. Никакие чужие worktrees/branches не удалялись.
- Официальные технические ссылки: Android TextToSpeech API (асинхронный speak и utterance callbacks), WorkManager persistent background work, Qwen3-0.6B-GGUF model card (Apache-2.0, Q8_0).

## 2027-01-02 — повторная инвентаризация GitHub/Termalin после PR #620

- Актуальный GitHub `main`: `4a76cf9a8248e098e82b07188bde7567779a9960`; PR #615, #618 и #620 merged.
- Открытые PR на момент проверки: #619 (source-contract tests/docs, head `a818c08`, CI queued), #621 (TTS cancellation/backpressure + fallback status, head `c13ac99`, новые CI checks ещё не опубликованы), #622 (DevAgent docs, CI pending), #623 (paper approval expiry, Rust Agent Quality passed; full CI pending) и #624 (Python static-analysis fixes; локальные ruff/compileall/training tests passed, full CI pending).
- Изолированная интеграция PR #619 + #620 + прежнего head PR #621 прошла без merge conflicts; root Python suite: 950 passed, 128 subtests. `FILE_MANIFEST` current; `git diff --check` passed после удаления лишних пустых строк в четырёх avatar-файлах кандидата.
- Standalone DevAgent server checkout `7e2f036` собран: CMake Release + CTest 26/26 passed. Его три локальных коммита не перенесены: текущий GitHub main `c1c75e6` уже содержит более сильную schedule-aware idempotency и эквивалентную изоляцию тестовых временных каталогов. Fetch private repo с Termalin заблокирован отсутствующими HTTPS credentials; ветка сохранена.
- Termalin AutoMindAI reconciliation worktree `4e65898` отстаёт от текущего main на 33 коммита, но его уникальный diff от merge-base ограничен `MainActivity.kt`, `FILE_MANIFEST.txt` и одним reconciliation report. Устаревшую ветку не переключали и не перезаписывали.
- На Termalin нет развёрнутых AutoMindAI/DevAgent systemd units или Docker/Podman контейнеров; хост работает под `tini`. Локальный inference endpoint на 11434/8080 не слушает. Это среда разработки, а не production runtime.
- В интеграционном кандидате подтверждено 950 Python tests и 128 subtests; отдельно standalone DevAgent CTest 26/26. Физический Android GPU/audio E2E и production service deployment остаются неподтверждёнными.


## 2027-01-02 — PR #615 merged: естественный взгляд 2D/3D и устойчивый Android validation CI

- PR #615 merged в GitHub main: a432d50ba4f58a900db6ae4ab5da83b758249a90; серверный main fast-forward-синхронизирован с тем же SHA.
- Общий deterministic gaze resolver подключён к 2D Canvas portrait и 3D Filament MHR. Явное направление взгляда приоритетно; ambient gaze ограничен состояниями idle/listening/thinking; первый idle packet запускает activity timer.
- Android APK workflow позволяет выполнять validation-only debug build без постоянного release signing secret; публичная публикация остаётся заблокирована без проверенного stable signer.
- PR #614, #616 и #617 закрыты как дубли, поскольку CI/avatar изменения включены в #615.
- CI: GitHub Qt build и Android emulator instrumentation завершились success. AutoMindAI CI run 53334385746 оставался неполным (Android Rust preview в работе, несколько runner jobs в очереди) на момент обновления.
- Независимая локальная проверка эквивалентной реализации: Kotlin/Java compile, 274/274 Android unit tests, assembleDebug, CMake arm64-v8a/x86_64, lintDebug, zipalign и APK signature v2 прошли. Debug APK — validation-only, не production release.
- Avatar contract suite 17/17 passed. Полный root Python suite в отдельной восстановленной ветке: 943 passed, 128 subtests, 7 failures в старых contracts вне avatar gaze; не объявлять полный Python suite зелёным.
- Физическая GPU/Filament проверка и визуальная оценка симметрии на Android остаются pending.

## 2027-01-02 — PR #574 merged: Qwen3-TTS PCM mouth envelope в main

- PR #574 merged в main коммитом a2f530b2666c4a1965429a54680ccceff326542a; базовый PR #570 уже merged коммитом 37be72a659b9ca72b1a534bc95f5f7aa7b2f393c.
- В main добавлены PCM/WAV RMS envelope Qwen3-TTS playback, 2D portrait/Canvas и Filament MHR jaw shape_69, с сохранением приоритета явных viseme poses и fallback для MP3/OGG/Android TTS.
- Совместная локальная проверка на базе main: Android JUnit 230/230; clean Gradle build, APK и AndroidTest APK successful (93 tasks); CMake arm64-v8a и x86_64; lint 0 errors/154 warnings.
- Root Python suite: 895 passed, 2 warnings, 128 subtests. Gateway: Speech 9/9, Memory 34/34, Chat 22/22 — 65/65.
- Debug APK: 34,851,779 bytes; SHA-256 2f6cc42bf8e54a8086c042ac969d5c0ab2d88fe154969de4698b5e3f9b2cf726; zipalign и APK Signature Scheme v2 verified. Это debug candidate, не production release.
- Повторная connected instrumentation попытка на combined tree была остановлена из-за зависания PackageManager в software TCG AVD до завершения install; это не записано как PASS. На merged #570 отдельно прошли 10/10 instrumentation tests, включая тот же MainActivitySmokeTest и voice service manifest.
- Остались отдельные проверки: физический 3D GPU, microphone/STT/TTS E2E, live provider, screen-off/interruption и phoneme/viseme lip-sync.

## 2027-01-02 — PR #574 перенесён на main после merge #570

- Main после merge PR #570: 37be72a659b9ca72b1a534bc95f5f7aa7b2f393c. PR #574 и его avatar PCM envelope повторно объединены с этой базой; conflicts были только в документах, кодовые изменения MainActivitySmokeTest применены автоматически.
- На точном rebased tree: Android JUnit 230/230, 0 failures/errors/skipped; clean Gradle :app:testDebugUnitTest :app:assembleDebug :app:lintDebug :app:assembleDebugAndroidTest — BUILD SUCCESSFUL, 93 tasks; CMake arm64-v8a и x86_64; lint 0 errors/154 warnings.
- Root Python suite: 895 passed, 2 warnings, 128 subtests. Gateway: Speech 9/9, Memory 34/34, Chat 22/22 — 65/65. FILE_MANIFEST --check и git diff --cached --check passed.
- Debug APK: 34,851,779 bytes; SHA-256 2f6cc42bf8e54a8086c042ac969d5c0ab2d88fe154969de4698b5e3f9b2cf726; zipalign и APK Signature Scheme v2 verified.
- Повторный connectedDebugAndroidTest для combined tree был остановлен после длительной блокировки PackageManager в software TCG AVD: install APK/test package не завершился, тестовые результаты не появились. Это не отмечено как PASS. На merged PR #570 code head ранее успешно прошли 10/10 connected tests с тем же MainActivitySmokeTest lifecycle fix.
- Физический 3D GPU, live provider, microphone/STT/TTS E2E и физический Android остаются непроверенными. Debug APK не является production release.

## 2027-01-02 — PR #570: connected Android instrumentation исправлен и слит

- MainActivitySmokeTest переведён с ненадёжного Instrumentation.ActivityMonitor на ActivityLifecycleMonitorRegistry, callback и latch; ожидание CREATED/STARTED/RESUMED до 90 секунд, очистка callback в finally.
- Android 15/API 35 Google APIs x86_64 AVD (software TCG): connectedDebugAndroidTest — BUILD SUCCESSFUL, 10 tests, 0 failures, 0 errors, 0 skipped.
- PR #570 merged в main: commit 37be72a659b9ca72b1a534bc95f5f7aa7b2f393c. Physical-device audio E2E, screen-off/interruption, live provider и физический GPU остаются отдельными проверками.

## 2027-01-02 — PR #574: повторная проверка и интеграция с PR #570

- Актуальный PR #574 head: a8fe8715e74d624b0bd01ae402b95c8f7f4214eb; кодовая база, проверенная локально: e4ec6419debceddbd51c67cf49a35e0c86590049 (верхний commit содержит только документацию).
- PR #570 после успешной проверки Android instrumentation слит в main коммитом 37be72a659b9ca72b1a534bc95f5f7aa7b2f393c; code fix ada66980f8b795f036b80f4d1dc8d0f3017cb4db исправляет ожидание lifecycle в MainActivitySmokeTest.
- Проверка точных кодовых ревизий: PR #574 — Android JUnit 207/207, Python 884 passed, Gateway 65/65, DevAgent CTest 27 passed / 2 skipped; APK 34,806,830 bytes, zipalign и APK v2 signature verified. PR #570 — Android JUnit 221/221, Python 895 passed, focused contracts 34/34, Gateway 65/65; APK 34,851,763 bytes, zipalign и APK v2 signature verified.
- При первой сборке объединённого кода обнаружена API-регрессия: BackgroundVoiceConversationService не передавал новые обязательные onAmplitudeAvailability/onAmplitude параметры Qwen3TtsPlayback. Добавлены явные no-op callbacks: фоновый сервис не связан с UI-рендерером; локальная амплитуда остаётся в foreground Activity. Повторная сборка прошла.
- Совмещённая точная сборка: clean :app:testDebugUnitTest :app:assembleDebug :app:lintDebug --no-daemon — BUILD SUCCESSFUL, 63 tasks; Android JUnit 230/230, 0 failures/errors/skipped; native CMake arm64-v8a и x86_64; lint 0 errors, 154 warnings.
- Полный Python suite объединённой ветки: 895 passed, 2 warnings, 128 subtests. Gateway suites: Speech 9/9, Memory 34/34, Chat 22/22 — 65/65. FILE_MANIFEST.txt --check и git diff --cached --check проходят после повторной генерации manifest уже с отслеживаемыми merge-файлами.
- Итоговый debug APK: 34,851,747 bytes; SHA-256 44d7095eea6fafd5b5aa89d92550b1c6ad924d2ec6748b3017dc18988c678793; zipalign verification successful; APK Signature Scheme v2 verified. Это debug candidate, не production release.
- PR #570 закрыт как merged в main (merge commit 37be72a659b9ca72b1a534bc95f5f7aa7b2f393c). PR #574 перенесён поверх актуального main; локальная интеграционная проверка повторяется на новом head. GitHub Actions для исходного PR #574 ранее были queued/pending без runner.
- Физический 3D GPU/runtime, microphone handoff и live-provider audio E2E не подтверждены на физическом устройстве. RMS envelope управляет раскрытием рта по энергии PCM, но не обеспечивает phoneme/viseme alignment.

## 2027-01-01 — PR #570 exact head 3cd23e2: исправление контракта и повторная полная проверка

- Исправлен устаревший Python source-contract для background → foreground microphone handoff: тест проверяет вычисление `microphoneReleased` и текущий release result, а не удалённую форму прямого `if (resultCode == ...)`.
- Runtime fix из родительского commit `b8c97f7` сохраняет порядок: `ProcessMicrophoneReleaseGate.confirmRelease()/block()` вызывается до проверки `isFinishing/isDestroyed`, поэтому late ResultReceiver после Activity teardown не оставляет gate в RELEASING.
- Exact PR head: `3cd23e2f41ad8c8cefb481d8d2de923a5979320a`; base main: `1cbaabd1b96be543f9706ea369c0a07f28afa998`.
- Полный root Python suite: **895 passed, 2 warnings, 128 subtests**; focused Android/chat/voice contracts: **34/34**; Speech Gateway 9/9, Memory Gateway 34/34, Chat Gateway 22/22 — **65/65**.
- Android JUnit: **221/221**, 0 failures, 0 errors, 0 skipped. `:app:testDebugUnitTest :app:assembleDebug :app:lintDebug` — **BUILD SUCCESSFUL**. Native CMake built for arm64-v8a and x86_64.
- Android lint: **0 errors, 154 warnings**. FILE_MANIFEST current; `git diff --check` passed.
- Debug APK: **34,851,763 bytes**; SHA-256 `c26675a9c3e9718a20c16596f3d50a677f1ad19c79917923cb1a6ef2a1b82943`; zipalign and APK Signature Scheme v2 verified. APK is a debug candidate, not a production release.
- GitHub Actions for exact head still queued/pending (9 workflow runs; runner not assigned). Android instrumentation and physical-device audio E2E remain unverified; Termalin host has no `/dev/kvm` and no physical Android attached. PR #570 remains open; merge not performed.
- Termalin recovery: JDK 17 + Android SDK Platform 37/Build Tools 37/NDK 27.2/CMake 3.22.1 installed on the restored node. Older server checkout's 13 tracked modifications + 14 untracked files were preserved in a verified recovery snapshot; no reset or destructive cleanup performed.

## 2027-01-01 — PR #570: Android background voice и исправление компиляции

- Исправлена гонка handoff при пересоздании Activity: process-scoped ProcessMicrophoneReleaseGate блокирует новые захваты на всём интервале ожидания release callback; успешный callback открывает gate, тайм-аут/ошибка блокирует до перезапуска процесса.
- Foreground Faster-Whisper запись теперь отменяется при Activity.onStop(); повторный захват разрешается только после фактического AudioRecord.release() callback.
- Исправлена гонка позднего ResultReceiver при background → foreground handoff: process gate теперь открывается/блокируется до проверки isFinishing/isDestroyed. Уничтоженная Activity больше не оставляет gate в RELEASING после успешного release сервиса.
- Исправлены устаревшие background-voice Python contracts: проверяется динамический RESULT_MICROPHONE_RELEASED/FAILED и актуальная release barrier, а не удалённая форма вызова.

- Добавлен BackgroundVoiceConversationService с foreground microphone service, постоянным уведомлением STOP, exported=false и разрешениями Android 13+.
- Сервис маршрутизирует SpeechRecognizer/Faster-Whisper → Chat Gateway/cloud/local provider → Qwen3-TTS/Android TTS; история использует EncryptedAiSettings.
- Исправлен stop/handoff race: ожидание callback отмены активного Android SpeechRecognizer и release callback от AudioRecord; если SpeechRecognizer не подтверждает остановку за 2,5 секунды, сервис сообщает об отказе и Activity не запускает второй захват.
- Исправлен Kotlin compile blocker: удалён дублирующий orphan-фрагмент stopVoiceConversation() с лишним }) { и ссылками на отсутствующие поля.
- Добавлены service manifest instrumentation test, policy/release callback unit tests, Python source-contract tests и docs/ANDROID_BACKGROUND_VOICE_RU.md.
- Кодовый commit: 8f53451; актуальный origin/main (1cbaabd) объединён в PR branch commit 3027cb8 без конфликтов.
- Проверки: Android 216/216 unit tests; assembleDebug и lintDebug успешны (0 lint errors, 150 warnings); root Python 892 passed + 128 subtests; Android/chat/voice contract subset 31 passed; Chat Gateway 22/22, Speech Gateway 9/9.
- Debug APK: 35,017,542 bytes, SHA-256 84ccf89dde319862add4eca31347963cc66c1805747576cc00a1c24adf715abf; zipalign и Signature Scheme v2 подтверждены.
- FILE_MANIFEST.txt обновлён и проверен. Instrumentation: манифестный тест прошёл на Google APIs AVD, но MainActivitySmokeTest не зелёный (status -1 после PackageManager installPackageLI process stop при параллельных Gradle installs); отдельный повтор тормозил на системных ANR. AOSP AVD без Google APIs загрузился, но отказал при установке APK с PackageManagerInternal.freeStorage NPE. KVM на Termalin отсутствует, TCG слишком медленный/нестабильный. Live provider и физический audio E2E остаются непроверенными.

Записи отражают проверенные изменения. Непроверенные runtime функции отмечаются отдельно.

## 2027-01-01 — Termalin повторная проверка Android и аудит MHR/Bevy ветки
- Проверена актуальная GitHub main: `145621291cc6023e3d6ff956c79f3822ad2f0271`.
- Локальная ветка `integration/android-mhr3d-bevy-on-main-20270101` была на 42 commits позади и на 3 commits впереди. После безопасного replay на актуальный main исходные изменения уже присутствовали в main; новый code PR не создавался.
- Generated Bevy AArch64 `.so` (83,133,904 bytes) не оставлен в Git: текущий `.gitignore` и CI workflow собирают его из Rust source. Резервные `.bak` файлы исходного checkout сохранены без изменений.
- Termalin: `:app:testDebugUnitTest --rerun-tasks` — 172 passed, 0 failures/errors/skipped; `:app:assembleDebug` — BUILD SUCCESSFUL; `:app:lintDebug` — BUILD SUCCESSFUL, 146 warnings, 0 errors.
- Локальный debug APK: 119,553,160 bytes; SHA-256 `c6b0c99d7ed38cf9a30f2cc9967023103064717f7f2931ff7f915271ecdceef1`. APK включает экспериментальную Bevy native library; это не production release.
- `git diff --check` и `FILE_MANIFEST.txt --check` прошли. Root Python suite не запускался: `pytest` отсутствует в активном Termalin Python environment.
- PR #570 остаётся открытым: обязательные GitHub workflow (включая CI run 5161, Gateway run 29, APK run 333 и instrumentation run 286) всё ещё queued; merge не выполнялся.

## 2027-01-01 — PR #571: проектная документация merged
- **Merge commit:** `e726a23da83ddca4729e8a1fc4ef27eb327389d2`.
- Обновлены PROJECT_STATE_RU.md, TASKS_RU.md и CHANGELOG_RU.md.
- Документы отражают Chat Gateway, Android candidate PR #570, gateway test suites, DevAgent и сохранность Termalin worktrees.
- Это docs-only merge; Android PR #570 остаётся открытым и ожидает обязательные CI checks.

## 2027-01-01 — PR #570: Android voice/chat/Chat Gateway integration (ожидает CI)
- **PR:** https://github.com/denisa141-wq/AutoMindAI/pull/570
- **Head:** `91d2fb5674586b2556794dbab4a5b8bae524d597`.
- Объединены voice UI resource fixes, legacy backup rules, encrypted conversation context, Chat Gateway integration и deterministic DPO preflight test fixtures.
- Android Chat Gateway: отдельный URL и bearer token; token хранится в Android Keystore. Маршрут local-first → Chat Gateway → direct cloud fallback.
- Добавлена endpoint policy: HTTPS для remote, HTTP только loopback, обязательный /v1 path, redirects disabled.
- Добавлена зашифрованная история последних двух завершённых turns и очистка контекста.
- **Проверки:** root Python 888 passed; Android 207 passed; assembleDebug/assembleDebugAndroidTest/verifyAndPublishDebugApkArtifact successful; lint 0 errors, 141 warnings; Chat Gateway 22/22; Memory 34/34; Speech 9/9; server/run_tests.py 65/65.
- **APK:** 34,819,199 bytes; SHA-256 `303c74764212382abbb0e77fdf7bfee0890dcf9b7dab70a430aa2867aac309bd`; APK Signature v2 и zipalign verified; artifact registry current/validated.
- **Ограничения:** GitHub CI ещё queued/pending; физическое устройство и connected instrumentation не проверены; Chat Gateway live provider не развёрнут.
- **Следующий шаг:** дождаться обязательных CI, затем проверить device instrumentation и live gateway.

## 2027-01-01 — Chat Gateway backend в main
- **Main commit:** `d736704474254f7e5e61681dd522dc291bc64c6e`.
- Добавлен отдельный authenticated OpenAI-compatible Chat Gateway.
- API: `POST /v1/chat/completions`, `GET /health`, `GET /v1/status`.
- Server-side provider key остаётся на сервере; Android использует отдельный bearer token.
- Ограничены request/response sizes, timeout и redirects; tool calls и streaming не включены.
- **Проверки:** Chat Gateway 22/22; Memory Gateway 34/34; Speech Gateway 9/9; server/run_tests.py 65/65.
- Live provider inference и production deployment не подтверждены.
- Local smoke test с dummy credentials: `/health` 200, authenticated `/v1/status` 200, unauthenticated `/v1/status` 401; процесс остановлен, upstream inference не выполнялся.

## 2027-01-01 — PR #539 merged, main Android build перепроверен
- **Merge commit:** `20fc3fa60a5c9878484359d864296c9c330cec41`.
- Android unit tests: 198 passed; assembleDebug и assembleDebugAndroidTest successful.
- APK 0.4.0: 34,790,798 bytes; SHA-256 `17f48d18ba1534bbddab665649ffce17183b759ef4715523092bc4d4050be738`.
- Signature v2 и zipalign verified.
- Connected instrumentation и physical-device checks не выполнены.
- На main обнаружены 3 root Python test failures (stale Android contract + два DPO preflight test fixtures); все исправления включены в PR #570.

## 2027-01-01 — DevAgent и gateway unit suites
- DevAgent CMake build successful; CTest 26/26 passed.
- Memory Gateway 34 passed; Speech Gateway 9 passed; Chat Gateway 22 passed.
- Server gateway runner 65/65 passed.
- Эти проверки не доказывают live PostgreSQL/Qdrant, STT/TTS model loading или external provider inference.

## 2027-01-01 — Termalin audit и резервирование
- Termalin host восстановлен; проверены GitHub main и серверные рабочие деревья.
- Основной checkout отставал на 63 commits и содержал 13 modified tracked files + 14 untracked entries; изменения не сбрасывались.
- systemd не запущен как PID 1, поэтому `systemctl` не может управлять сервисами; Docker и Podman отсутствуют. Termalin connector остаётся доступен.
- Созданы patch/archive snapshots и три Git bundles; каждый bundle прошёл `git bundle verify`.
- Daily backup draft keep_last=7 создан, но не активирован до подтверждения владельцем.

## 2027-01-01 — APK и синхронизация PR #577 (локальный голос и память)

- Проверены server worktrees, GitHub main и активные ветки. Уникальных серверных изменений поверх GitHub для ветки local voice/memory не найдено; GitHub содержал более свежий on-device recognizer commit, он сохранён в интеграции. Основное старое checkout и резервные .bak/patch/bundle не переписывались.
- Серверная рабочая копия и GitHub PR #577 совпадают по tree SHA `4904ebdec7c1da246e3c78b6c57d885c7c3a03d7`; head `fec766f311817282471c5edeaa52661c6ba9a07a`, base main `3b0265e7311f41827376a5d8f07202931847b98b`.
- Исправлены загрязнённые terminal EOF в Kotlin sources, пропуск нового LocalSpeechRecognition в FILE_MANIFEST, Android API 31 lint guard без изменения minSdk 26 и resource strings локального распознавания.
- Android JUnit **230/230**; Python **895 passed, 2 warnings, 128 subtests**; Gradle clean/test/assembleDebug/assembleDebugAndroidTest/lintDebug — BUILD SUCCESSFUL; CMake arm64-v8a и x86_64; lint **0 errors / 11 warnings**; FILE_MANIFEST/theme parity — passed.
- Debug APK: **35,176,558 bytes**; SHA-256 `bfffb534eee9963a06d8ea30b74a7f16ef361ff1caf83f60a4ca04dd008d70f1`; zipalign и APK Signature Scheme v2 проверены. APK не является production release.
- Основной мобильный чат — strict local Qwen3 0.6B с локальной памятью, без сетевого fallback; STT — Android on-device SpeechRecognizer (API 31+) с офлайн-пакетом русского языка, сетевой fallback выключен. Background voice service остаётся gated до интеграции local Qwen runtime.
- GitHub Actions на точном head при последней проверке queued/pending; PR #577 открыт, merge в main не выполнен. Финальный instrumentation и физический audio E2E не заявляются как пройденные.
- Создана резервная копия всех git refs перед синхронизацией: `/mnt/data/automindai-backups/pre-sync-20270102.bundle`; SHA-256 `5ef84e2ac582bfc656529cecf9d669d2125558ec66e7775c3c778b39afe6c71c`.

## 2027-01-02 — 2D/3D аватар: процедурные микросаккады взгляда

- Добавлена единая AvatarPresentationPolicy для небольших детерминированных горизонтальных/вертикальных движений глаз в idle/listening/thinking.
- 2D Expressive и Filament MHR используют одну политику; явное направление взгляда остаётся приоритетным.
- Для Filament обновляются только проверенные MHR morph channels 14–21; во время речи/прерывания/error ambient gaze отключён.
- Добавлены unit tests на границы, детерминизм, activity gate и explicit gaze override.
- Исправлена инициализация activity timer в Filament: первое состояние idle теперь также запускает локальную шкалу времени.
- 2D Expressive и Filament используют единые resolveGazeX/resolveGazeY; процедурный взгляд ограничен разрешёнными состояниями и не затрагивает речь/error.
- Локальная проверка: 276 Android unit tests, 16 avatar contract checks и 11 Android build-contract tests прошли; lint без ошибок; debug APK собран, подпись v2 и zipalign проверены.

## 2027-01-02 — аудит main и развитие Android 2D/3D avatar

- GitHub main проверен: be1cd201ebd277483364a46107062aac1d3b6b3c; PR #577 и #611 merged; открытых PR нет. Termalin online, постоянные JDK 17 и Android SDK доступны.
- Для точного main сохранён и проверен APK 0.4.1+be1cd201ebd2 (versionCode 1754), SHA-256 2a4dfafb72d91c49e86dad6e4bbd826db05965240294ebdc35de49905e8ebd6; 272 unit tests, lint passed, zipalign и signer fingerprint verified.
- GitHub Actions run 53331713700 остановился на отсутствии repository secret AUTOMINDAI_ANDROID_SIGNING_JSON до Gradle. В локальной ветке добавлен optional-signing путь: debug validation продолжает работу, public release job пропускается без stable signer; malformed supplied secret по-прежнему приводит к ошибке.
- В Android 2D/3D ветке feature/android-avatar-natural-gaze-fix-20270102 добавлены общий deterministic gaze resolver, приоритет явного gaze, безопасная инициализация activity timer и тесты. 276 Android unit tests passed; 27 focused Python contracts passed; YAML workflow parsed.
- Полная clean Gradle APK/lint сборка на этой ветке ещё не подтверждена. Не публиковать APK и не сливать ветку до завершения сборки и проверки diff.

## 2027-01-02 — обновление контрактных тестов после PR #615

- Актуальный GitHub main: 81c3c7eab4b20677e8ada97ddbec827df6ec67ac; код PR #615 (avatar gaze + resilient APK CI) находится в ancestor a432d50ba4f58a900db6ae4ab5da83b758249a90.
- На точном main исправлены 7 устаревших Python source-contract tests: background voice gateway wiring, avatar status handling, Build Tools 37 signer fixture, Android voice resources, exact APK workflow artifact selection и deferred WorkManager startup.
- Root Python suite: 949 passed, 128 subtests passed; 57 focused Android/CI contracts passed; FILE_MANIFEST current; git diff --check passed.
- Новый APK для актуального main ещё не подтверждён; сохранённый APK be1cd201 не является артефактом 81c3c7e.
- Изменения находятся в ветке fix/python-contracts-after-pr615-main81c3-20270102; commit/PR pending.

## 2027-01-02 — APK для текущего main 81c3c7e

- Clean Gradle verification для точного main 81c3c7e: BUILD SUCCESSFUL; 276 Android unit tests passed; CMake arm64-v8a и x86_64; lint 0 errors / 49 warnings.
- APK 0.4.1+81c3c7eab4b2, versionCode 1758, 647,439,530 bytes; SHA-256 9b707e07c7479397ca9ec33344f2d6835a0dce7eac07d59dad79bac52c8a3952. Manifest identity, bundled Qwen3 model size/hash, zipalign и APK Signature Scheme v2 verified.
- Signer certificate SHA-256 598d8635e492653cc9370de2cc62449c75dbce7f9241c4e22f6b8e9c50268196 (Android Debug). Это validation APK, не production Release.
- APK и BUILD-INFO сохранены в постоянном хранилище /mnt/workspace/AutoMindAI-builds/2027-01-02/.
- Root Python suite: 949 passed, 128 subtests; 57 focused Android/CI contracts passed. FILE_MANIFEST current.
- GitHub checks: Linux ASan/UBSan, Linux CMake, Windows Win32, PostgreSQL, Python Gateway and DevAgent passed; Android debug build, Windows x64 and Qt Linux/Windows ещё in progress на момент проверки.

## 2027-01-02 — текущие PR

- PR #618 открыт для smoothstep blink easing; head d419a7f. Локально Android unit tests 276/276 и lint 0 errors / 49 warnings; GitHub checks ожидают завершения.
- PR #619 открыт для 7 устаревших source-contract fixes и обновления проектных документов; head 062ff68. Root Python 949 passed, 128 subtests; focused contracts 57 passed; GitHub checks queued.
- PR #616 закрыт как superseded PR #615; PR #614 и #617 также закрыты как superseded. Ветка и история сохранены.

## 2027-01-02 — аудит DevAgent server/GitHub sync

- GitHub DevAgent main: c1c75e6516046f865b2cd1c94b178012dda8708d; Ubuntu and Windows CI passed; open PRs: 0.
- Server clone remains at local main 7e2f036 (3 commits ahead of cached origin/main faebcac); CMake Debug build with GCC 11.4/CMake 3.22.1 succeeded and CTest 26/26 passed.
- Compared local commits with GitHub main: remote RuntimeSupervisor enqueue idempotency is stronger because it also compares not_before timestamp; remote main already contains unique_temp_path test isolation. Local 805e75e/8b3c0ef/7e2f036 changes are superseded or weaker and were not pushed.
- Created backup branch backup/devagent-server-main-7e2f036-20270102. Server git fetch is blocked by missing HTTPS credentials; SSH host key verification is unavailable. No destructive reset or force-push performed.


## 2027-01-02 — устранён сетевой download в APK build tests

- Добавлен test-only fake curl shim в repeated-build fixture. После cleanup второй build больше не обращается к Hugging Face и не скачивает pinned 639 MB GGUF.
- Полный root Python suite повторно прошёл: 949 passed, 128 subtests passed за 46.46 s; FILE_MANIFEST current, git diff --check passed.


## 2027-01-02 — повторный аудит репозитория и исправление trading approval expiry

- Текущий GitHub main: 4a76cf9a8248e098e82b07188bde7567779a9960 после merge PR #620. PR #615, #618 и #620 merged; PR #619, #621, #622 и #623 открыты.
- PR #620 merged после успешных AutoMindAI CI, Qt build и Android instrumentation. PR #619: прежняя ревизия прошла AutoMindAI CI и Qt; новая ревизия документов ожидает повторного CI. PR #621 зависит от #619.
- На сервере CTest: 105/105 passed; `python3 tools/update_file_manifest.py --check`: FILE_MANIFEST current.
- PR #623 добавляет срок действия одобрения бумажной сделки на основе свежести market quote и order intent. Первая Rust Agent Quality проверка нашла rustfmt formatting; форматирование исправлено. Следующая Rust Agent Quality проверка прошла formatting, Clippy и tests выполняются.
- Серверная рабочая копия синхронизирована с PR #623 head cf2a775880d489c4bb9638db55d4ae2c8c8f50fb. Исходный локальный commit 051b1e7 сохранён отдельной backup branch.
- Инвентаризация Git: 82 worktree, 142 local branches, 94 remote-tracking branches, 11 prunable worktree records. Очистка worktree и unreachable Git objects не выполнялась, чтобы не удалить данные параллельной разработки.
