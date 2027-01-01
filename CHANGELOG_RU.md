# AutoMindAI — журнал изменений

## 2027-01-01 — PR #570: исправлен connected Android smoke test

- Исправлена причина повторяемого падения `MainActivitySmokeTest`: `Instrumentation.ActivityMonitor.waitForActivityWithTimeout()` пропускал Activity, запущенную через `targetContext.startActivity()`, несмотря на последующий AndroidX lifecycle callback и фактический RESUMED.
- Вместо ActivityMonitor теперь используется `ActivityLifecycleMonitorRegistry`, `ActivityLifecycleCallback` и `CountDownLatch`; ожидание завершается на CREATED/STARTED/RESUMED, timeout увеличен до 90 секунд для software TCG. Callback снимается в `finally`, запущенная Activity закрывается.
- Code commit: `ada66980f8b795f036b80f4d1dc8d0f3017cb4db`.
- Android 15/API 35 Google APIs x86_64 AVD (TCG, без KVM): `:app:connectedDebugAndroidTest` — **BUILD SUCCESSFUL**, **10 tests, 0 failures, 0 errors, 0 skipped**. Manifest, MainActivity UI smoke и 8 KnowledgeNoteDeleteTransaction tests passed.
- Root Python suite: **895 passed, 2 warnings, 128 subtests**. FILE_MANIFEST current; `git diff --check` passed.
- APK production source не менялся в этом test-only commit: debug APK 34,851,763 bytes, SHA-256 `c26675a9c3e9718a20c16596f3d50a677f1ad19c79917923cb1a6ef2a1b82943`; zipalign и APK Signature Scheme v2 verified.
- Успешный connected test на эмуляторе не заменяет физический microphone/STT/TTS E2E, screen-off/interruptions, GPU/lip-sync и live gateway/provider. GitHub Actions для актуального PR head требуется перепроверить отдельно.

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
