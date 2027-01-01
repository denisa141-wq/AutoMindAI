# История изменений AutoMindAI

## 2027-01-01 — Backend Gateway

- Добавлен Chat Gateway с OpenAI-compatible endpoint `/v1/chat/completions`.
- Provider API key и upstream model хранятся на серверной стороне; Android использует отдельный bearer token.
- Добавлены HTTPS-only upstream policy, запрет redirects, ограничения запросов/ответов/токенов и sanitization upstream errors.
- Добавлено 22 теста Chat Gateway; общий локальный набор Speech + Memory + Chat: 65/65 passed.
- Общий runner `server/run_tests.py` расширен на три gateway.
- Добавлена документация Backend и Android connection contract.

## 2027-01-01 — Backend CI

- Подготовлены Speech и Memory Gateway contract tests для отдельного GitHub Actions workflow.
- Sentence Transformers загружается только при первом реальном embedding inference, а не при импорте API.
- PR #550 закрыт как дублирующий; единый PR #553 включает CI, Chat Gateway и lazy-load fix.
- PR #553 перебазирован на актуальный `main`; GitHub Actions запущены, результаты ещё ожидаются.

## 2027-01-01 — Android voice/chat/history integration candidate

- PR #558 adds AudioRecord/VAD, Faster-Whisper with Android SpeechRecognizer fallback, Qwen3-TTS/Android TTS fallback, shared general-purpose chat prompt and SQLite conversation history.
- Exact PR #558 head 810737b440e5ff018f1d880f273d4540db7830d1: 204 Android unit tests passed; Debug APK and instrumentation APK packaged for arm64-v8a/x86_64; APK v2 signature verified. Instrumentation methods did not execute because the AVD was not available at that check.
- PR #549 adds WSS bearer authentication and bounded reconnect. Combined local merge of #558 + #549 was conflict-free. An initially failing test used a hyphenated string as a supposed whitespace token; corrected test uses an actual space and a forbidden colon. Combined Android unit tests passed: 208/208.
- Both Android PRs require refreshed base/CI checks against current main before merge. Physical-device voice and live gateway tests remain outstanding.

## 2027-01-01 — Android voice resource and backup hardening
- Голосовые статусы и сообщения перенесены в Android string resources; добавлены contract tests на наличие ресурсов и их использование в MainActivity.
- Для legacy backup configuration добавлен fullBackupContent с исключением root, files, databases, shared preferences и external storage. Современные dataExtractionRules сохранены; allowBackup остаётся false.
- Изменения перенесены только из безопасной части старого PR #560; устаревшие MainActivity, automotive-specific prompt и откат chat/history не переносились.
- Проверки: avatar/resource/network-pairing contract tests — 25/25 passed; manifest check и git diff --check — passed.

## 2027-01-01 — итоговая локальная Android-сборка интеграционного кандидата
- На свежей базе main, объединяющей voice/chat/history, WebSocket auth, Android resources и backup exclusions, прошли 208 Android unit tests (0 failures/errors/skipped).
- :app:assembleDebug, :app:assembleDebugAndroidTest и :app:lintDebug завершились успешно; lint: 154 warnings, 0 errors/fatal.
- Debug APK: 34 814 575 байт; SHA-256 07b5997fddb35806960d48d29bee91fba6e95ddac9b3f9d1fa4979c8ae3f4945; APK v2 signature verified. AndroidTest APK упакован.
- FILE_MANIFEST check и git diff --check прошли.
- Connected instrumentation и физическое устройство не проверены; артефакт остаётся debug APK, не release.

## 2027-01-01 — изоляция optional ML preflight tests
- Перенесены две тестовые правки PR #566 в текущую интеграционную копию: проверки DPO/preflight моделируют доступность optional ML modules независимо от пакетов, установленных на CI runner.
- Повторная проверка training_engine/tests и synthetic trajectory tests: 71 passed, 5 subtests passed; 2 предупреждения SWIG, без failures.
- Обновлены FILE_MANIFEST и проектное состояние. Реальные ML packages или production training runtime этой правкой не устанавливались.

## 2027-01-01 — полный Python набор и попытка connected instrumentation
- Полный Python suite на актуальном integration worktree: 886 passed, 128 subtests passed, 1 предупреждение Starlette/httpx deprecation.
- Training suite: 71 passed, 5 subtests passed; optional ML import/preflight тесты изолированы от набора пакетов CI runner.
- Android connected instrumentation на AVD API 35 завершилась INSTRUMENTATION_FAILED; uninstall вернул DELETE_FAILED_INTERNAL_ERROR. В тот же период AVD использовался параллельными Android jobs, в logcat зафиксированы PackageManager contention и отсутствие target package. Этот запуск не засчитывается как успешный и требует повторения на свободном AVD.
