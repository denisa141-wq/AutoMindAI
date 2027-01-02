

## 2027-01-02 — Device Gateway signed-sequence schema and Android parser hardening

- Cross-language protocol schema now explicitly caps `sequence` and `next_sequence` at `2^63-1`, matching SQLite INTEGER, C++ validation and Kotlin Long.
- Android `JSONObject.getLong/optLong` could coerce an out-of-range JSON number; DeviceEnvelope and gateway-session parsing now accept only exact integer Number types and reject overflow values.
- Added Python schema assertions, Kotlin envelope/session overflow tests and a C++ maximum-sequence rejection test. PR #639 head `59281ab`; Android-specific JUnit for the new parser tests is being verified locally and by GitHub CI.
- Local validation: Device Gateway Python 45 passed + 5 subtests; CTest 5/5; full root pytest 986 passed, 1 warning, 133 subtests; Ruff, compileall, manifest and diff-check passed.
## 2027-01-02 — Device Gateway sequence overflow hardening

- Audit PR #631/#632/#633 found that message `sequence` accepted arbitrary positive Python integers, while SQLite INTEGER and Android/Kotlin Long are signed 64-bit. A value above `2^63-1` could raise `OverflowError` during durable reservation or be unrepresentable on Android.
- PR #639 current head `19e541d8ff5c93bea0f46e248e2e4c93e8b3d3bf` merges the latest PR #633 handshake fixes, cleans up two contract fixtures and adds explicit JSON Schema maximum `9223372036854775807` to message and session sequence fields. Android decoding now rejects JSON numeric values outside signed 64-bit instead of allowing `getLong/optLong` coercion; C++ and Kotlin overflow regressions were added. The previously orphaned C++ protocol test is now registered as a CMake/CTest target.
- Device Gateway Python tests: 45 passed + 5 subtests; targeted CTest: 5/5; new CMake target build + CTest 1/1; full CTest 107/107 on integrated snapshot; full root Python suite: 986 passed, 1 warning, 133 subtests. Android JUnit 287 passed; Ruff, compileall, FILE_MANIFEST and `git diff --check` passed. GitHub CI for PR #639 remains pending; merge is gated on the stacked PR chain.

## 2027-01-02 — full offline APK artifact upload added and hardened

- В PR #621 head `55cd0d5` workflow использует `actions/upload-artifact@v7` после проверки APK identity, signature, zipalign и встроенной Qwen GGUF.
- В один flat artifact `AutoMindAI-Android-offline-${github.sha}` включаются `app-debug.apk`, `AutoMindAI-offline-apk-build-info.txt` и `AutoMindAI-offline-apk.sha256`; metadata содержит source revision, package/version, APK/model byte sizes и hashes, а также явно указывает Debug certificate (not release-signed).
- Retention 14 дней, compression-level 0, `if-no-files-found: error`. Artifact upload не выполняется до успешного прохождения всех проверок.
- Exact-head root pytest 954 passed / 128 subtests; focused voice/APK/model-bundle contracts 15 passed; Android JUnit 283 passed; YAML parse, FILE_MANIFEST и git diff --check passed. Full-bundle run #81 (`53362072446`) на текущем head pending; файл пока не объявляется доступным для скачивания.

## 2027-01-02 — локальная Android сборка текущего GitHub head

- Worktree приведена к точному GitHub PR #621 head `bb47868573b1ac90006c748b63c65ca22552ee78` (tree `38e082d0c9efea10e3ade218328b5c75a47395d9`).
- `testDebugUnitTest`, `assembleDebug`, `lintDebug` прошли на этой tree; JUnit 283 passed, 0 failures/errors/skipped.
- APK debug на точном GitHub head `bb47868573b1ac90006c748b63c65ca22552ee78`: 35,262,002 bytes, SHA-256 `ccd5c2a32dd26a3856e687e2b89b16474e90ca66d6418809b9f9914cff539e7c`; package `com.automindai`, versionCode 1767, versionName `0.4.1+bb47868573b1`; manifest source SHA exact, ZIP alignment и APK Signature Scheme v2 verified. APK не содержит GGUF и не является full-offline bundle.
- `lintDebug`: 40 non-fatal findings (36 SetTextI18n, 3 UnusedResources, 1 UseKtx), 0 errors. Добавлена задача AM-026 для контролируемой локализации/cleanup.

## 2027-01-02 — Device Gateway audit and CI interpreter regression fix

- В Qt GitHub Actions установлен точный источник CI failure: `install-qt-action` меняет активный Python на 3.15, а CTest OAuth suite запускался через Python без `httpx`. PR #631 фиксирует `Python3_EXECUTABLE` на dependency-equipped Python 3.12; regression contract локально 16 tests + 5 subtests passed.
- PR #631 OAuth2 RFC 7662 adapter: HTTPS-only introspection, fail-closed errors, issuer/audience/time/claims validation, target/capability allowlists. PR #632 SQLite anti-replay state и PR #633 handshake identity/Origin/frame limits находятся в stacked PR chain; требуется синхронизировать base branches после #621/#631.
- Production federation не объявляется готовой: внешний identity/pairing issuer, TLS cert/key, Android durable outbox/offline queue, E2E encryption и desktop/multi-install clients ещё не внедрены.
- PR #630 merged в main `020230c`; Speech Gateway FlashAttention 2 теперь optional с PyTorch fallback.

## 2027-01-02 — обнаружен недостающий APK artifact upload (историческая запись)

- В run #59 для head `0dba321` workflow проверил full offline APK с Qwen GGUF, но `artifacts.total_count = 0`; скачиваемого файла не было.
- Исправление добавлено позднее в PR #621: upload APK, SHA256SUMS и BUILD-INFO после всех проверок. Текущее состояние и CI run описаны в верхней записи; tracking перенесён в AM-035. AM-025 остаётся задачей проверки реального Chat Gateway provider.

## 2027-01-02 — повторная серверная проверка объединённого Android PR #621

- После merge PR #630 серверный main worktree `/mnt/data/automindai-main-d031-20270102` fast-forward обновлён до `020230cf08b15080fe346d17695f67103f0db662`; Git tree `05f73d8ce67b6ebf60cb3442f7cc8315d2e4ac3c` совпадает с GitHub.
- На PR #621 branch после merge latest main: полный root pytest — 954 passed, 128 subtests; Android verified-build fixture — 7 passed; Training Engine — 100 passed; Speech Gateway — 14 passed; Ruff F, compileall, manifest и diff-check — passed.
- В старом main snapshot root pytest тесты `test_android_verified_build_script` реально загружали 639 MB GGUF в fixture; PR #621 включает fake curl/sha256sum/unzip fixture и устраняет этот сетевой побочный эффект. Старые тестовые процессы остановлены после подтверждения причины; новый полный suite на исправленном PR branch прошёл.
- PR #621 head `bb47868573b1ac90006c748b63c65ca22552ee78` обновлён merge-коммитом с main `020230c`; GitHub CI запущен заново, пока queued/in progress.

## 2027-01-02 — PR #623 и PR #630 merged в main

- PR #623 merged: `32c0ea8a176b393566093b530c0694d68c54041c`; paper approval expiry остаётся исключительно в simulation/paper trading.
- PR #630 merged: `020230cf08b15080fe346d17695f67103f0db662`; FlashAttention 2 optional, PyTorch attention fallback сохраняет запуск Speech Gateway без extension.
- PR #621 получил merge latest main; новая ветка проверяется отдельным CI head `bb47868573b1ac90006c748b63c65ca22552ee78`.

## 2027-01-02 — full offline APK with Qwen GGUF verified in GitHub Actions

- PR #621 workflow run #59 (`53353111285`) completed successfully for head `0dba321a45eb3fc7f6a82c8ad2b8a15cd98c9570`.
- GitHub Actions downloaded and verified the pinned Qwen3 GGUF, built Bevy MHR AArch64 native library, built/tested/linted the Android APK with bundled model, then verified APK identity, signature, alignment and embedded model.
- Workflow artifacts endpoint returned `total_count: 0`; APK was verified during CI but no downloadable APK was retained. Do not claim a user-downloadable APK exists.
- PR #621 overall AutoMindAI CI/Qt/server/legacy inventory checks remain pending/in progress; merge is still blocked until all required checks finish successfully.

## 2027-01-02 — PR #624 merged и серверная синхронизация

- PR #624 (Python static-analysis fixes) merged в GitHub main: `d0315901cd44964f3dbbb30933eed22cb636b7f9`; tree SHA `2c7f9665bff42704893d8f249ece5378cd5befbd`.
- На текущем Termalin host создана отдельная worktree `/mnt/data/automindai-main-d031-20270102`; commit и tree SHA совпадают с GitHub main. Активная worktree paper-trading PR #623 не переключалась и не изменялась.
- Проверки на сервере: Training Engine 100 passed; Ruff F checks passed; compileall passed; `git diff --check` passed; FILE_MANIFEST current.
- Полный root pytest сначала завершился collection errors из-за отсутствующего PYTHONPATH; повторный запуск с `PYTHONPATH=$PWD` выполняется в background job. Не объявлять root suite зелёным до получения итогового exit code.
- Новый Termalin host доступен, но это свежая Ubuntu 22.04 среда без Docker/Podman, NVIDIA runtime и активных Chat/Speech/Memory services. Production deployment не подтверждён.

# AutoMindAI — журнал изменений

## 2027-01-02 — Speech Gateway: optional FlashAttention fallback

- Проверена официальная документация Qwen3-TTS: FlashAttention 2 рекомендован для снижения GPU RAM, но не является обязательной функцией; официальный README описывает streaming capability на уровне моделей, при этом vLLM-Omni пока указывает только offline inference, online serving — позже.
- В PR #630 FlashAttention 2 импортируется условно; если extension отсутствует или не загружается, используется стандартный PyTorch/Transformers attention backend.
- Speech Gateway unit tests: 11/11 passed; compileall и manifest checks прошли. GitHub CI ещё ожидает runners.

## 2027-01-02 — расширенный аудит и синхронизация проекта

- PR #622 (DevAgent validation/sandbox documentation) merged в main: `e39106df99301782645bac003f4df503c8bc1432`. Серверная worktree синхронизирована с GitHub main; Git tree SHA совпадает, manifest проверен.
- PR #621 консолидирует TTS cancellation/backpressure, локализованные fallback status, optional Qwen GGUF asset path и обновлённые source-contract tests. CI ожидает завершения; PR пока не объявляется проверенным или merged.
- PR #623: expiry для paper risk approvals; live order execution не добавлен. PR #624: Python static-analysis fixes. Оба PR ожидают обязательные CI checks.
- Combined Python suite: 949 passed, 2 warnings, 128 subtests. Android JUnit: 27 passed; assembleDebug и lintDebug successful; lint: 44 warnings, 0 errors.
- Debug APK validation: 35,243,590 bytes, arm64-v8a + x86_64, zipalign и v2 signature verified; SHA-256 `ef122c256f4ce15dc73908946dd4dca8379d4d1e85ab4e221f2fe51706d79e21`. Debug-only, без встроенного GGUF, не проверен на физическом устройстве.
- Embedded DevAgent CTest: 31 tests, 0 failures, 2 skipped. Standalone DevAgent GitHub main CI Linux/Windows successful; устаревшая локальная standalone копия сохранена без принудительного push.
- Chat/Speech/Memory Gateway live deployment не подтверждён: сервисы не запущены на Termalin. Физический Android E2E остаётся блокером.
- PR #619, #625 и #626 закрыты как superseded; #627 и #628 закрыты как дубли PR #621.

## 2027-01-02 — DevAgent: повторная сборка и проверка изоляции

- Проверен актуальный embedded `main` `8bc289b75aa372b07212275d0246d29554f9b91a`; исходная рабочая копия оставлена без изменений.
- CMake Release configure/build с `AUTOMINDAI_DEVAGENT_ENABLE_LOCAL_LLM=ON` — PASS; CTest — 30 PASS, 1 SKIP из 31. Единственный SKIP — тест, требующий Landlock; ядро Termalin 5.10 возвращает `ENOSYS`.
- Подготовлен immutable GCC 11.4 x86_64 chroot toolchain: 22,867 entries, 380,919,864 bytes; manifest SHA-256 `415746da214a7516423ec64a7112b75f19bc8c5f3601af5303d5298298b6e8f1`.
- Положительный Build/Test Engine E2E через ChrootSeccomp прошёл в root-run test context. Это не доказывает доступность fallback для штатного непривилегированного systemd service.
- Исправлено устаревшее описание DevAgent README: теперь документированы уже реализованные proposal/candidate/verify handlers и реальные sandbox ограничения.
- Standalone DevAgent PR #100 merged; C++ CI run `53175640033` success на `c1c75e6516046f865b2cd1c94b178012dda8708d`.
- Следующие этапы: read-only GitHub adapter, отдельный минимальный privileged helper с узким IPC для production ChrootSeccomp, Windows Service lifecycle и fault/soak validation. Код, GitHub PR или deployment в этой записи не менялись.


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
