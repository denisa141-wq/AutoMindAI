# AutoMindAI — текущее состояние проекта

Обновлено: 2027-01-01. Состояние сверено с GitHub `main` и доступной Termalin-средой. Код, локальная сборка и работающий production runtime — разные уровни готовности.

## GitHub main
- Репозиторий: https://github.com/denisa141-wq/AutoMindAI
- Текущий main на момент подготовки интеграции: `d736704474254f7e5e61681dd522dc291bc64c6e`.
- PR #557 (source manifest после avatar merge), #554 (holdout/DPO pipeline) и #553 (authenticated Chat Gateway) слиты в main.
- PR #558 содержал Android voice/general chat/persistent history; PR #549 — клиентскую WSS bearer-auth и bounded reconnect. Из-за устаревшей базы и add/add конфликтов в общих документах подготовлен отдельный объединённый кандидат от свежего main. Этот кандидат требует собственного PR и CI перед merge.
- PR #560 не переносится целиком: его старый `MainActivity.kt` удаляет части Speech Gateway и SQLite history из #558, а изменённый prompt contract возвращает automotive-specific system prompt. Отдельно можно перенести безопасные resource/backup части после повторной проверки.
- PR #559 (background microphone foreground service) был закрыт без merge как устаревший stacked draft; его ветка и история сохраняются. Нужна повторная интеграция поверх актуального Android mainline.

## Android APK, chat и voice
- На точном head PR #558 (`810737b440e5ff018f1d880f273d4540db7830d1`) локально прошли 204 Android unit tests, `:app:assembleDebug` и `:app:assembleDebugAndroidTest`; CMake/NDK собрали `arm64-v8a` и `x86_64`.
- Debug APK был 34 806 670 байт; SHA-256 `0dcde0925646dc87a87ba1f9f5958bbc22c02a716d8446ffc3ac9bd9c186ffc1`; APK Signature Scheme v2 verified. Это проверенный локальный debug artifact, не release APK.
- После объединения #558 + #549 локальные unit tests прошли: 208/208, failures/errors/skipped — 0. Ошибка в тестовом примере токена была исправлена: исходная строка с дефисами не содержала пробел; валидатор не ослаблялся.
- Python avatar contract suite на обновлённом дереве: 16/16 passed. `FILE_MANIFEST.txt` regeneration/check и `git diff --check` прошли.
- Instrumentation APK был собран. Фактический запуск instrumentation на этом Android candidate не подтверждён: ранее AVD/PackageManager не завершили стабильный boot, поэтому тестовые методы не запускались.
- Android включает AudioRecord PCM16LE mono 16 kHz, VAD endpointing, Faster-Whisper HTTPS Speech Gateway и Android SpeechRecognizer fallback; Qwen3-TTS gateway и Android TextToSpeech fallback; общий general-purpose prompt для cloud/local AI; SQLite ConversationHistoryStore (ограниченная история до 200 user/assistant turn pairs).
- 2D portrait/Canvas и 3D MHR/Filament используют общий presentation state. Production phoneme/viseme timing и физическая GPU/устройство визуальная проверка не подтверждены.
- WebSocket PR #549 добавляет WSS auth на Android, bearer token в Android Keystore и bounded reconnect. Реальный совместимый server-side WebSocket endpoint пока не подтверждён; Chat Gateway текущего main — HTTP OpenAI-compatible proxy.

## Backend и обучение
- Speech Gateway: Faster-Whisper STT и Qwen3-TTS; Memory Gateway: PostgreSQL + Qdrant, outbox/reconciliation/dead-letter; Chat Gateway: authenticated OpenAI-compatible proxy `/v1/chat/completions`.
- На точном head PR #553 пройдены локальные tests: Speech 9/9, Memory 34/34, Chat 22/22 (65 всего), `compileall`, manifest check. PR #553 слит в main коммитом `d736704`.
- PR #554 слит в main коммитом `c17c79d`; затем на актуальном main `854e8a8` повторно прошли training tests: 71 passed, 5 subtests passed; compileall и manifest check passed. Два предупреждения — SWIG deprecation, не test failures.
- Unit tests используют mock transports/fixtures. Реальные provider credentials, доступность внешней модели, inference и production data stores не подтверждены.

## Termalin / runtime
- Доступный host `dsw-612782-c6746645-m66vg` — Alibaba Cloud PAI DSW Ubuntu 22.04.5 x86_64 development workspace, а не подтверждённая постоянная production VM.
- Последняя read-only проверка не обнаружила AutoMindAI DevAgent/Gateway runtime, PostgreSQL, Qdrant и слушающие порты 8765, 8766, 5432, 6333, 8000, 8080. DSW не запускался как production deployment.
- Termalin backup draft ожидает подтверждения владельца; успешный внешний архив и restore drill не подтверждены. Локальные Git bundles не считаются активной системой резервирования.
- Разные локальные worktree/checkout имеют расходящиеся истории или незакоммиченные/backup файлы; destructive reset/clean не выполнялись.

## DevAgent
- В отдельном репозитории `AutoMindAI-DevAgent` ранее слит PR #98 с изолированным Candidate Snapshot/Patch Verifier; Linux и Windows проверки для этого PR завершились успешно.
- Полная live-интеграция DevAgent с текущими Android/Backend endpoints ещё требует end-to-end проверки.

## Ограничения и критерии следующего этапа
- Сначала завершить свежий Android integration PR, GitHub CI и instrumentation; затем физическое устройство: микрофон → STT → AI → TTS → playback → history → avatar state.
- Поднять/подтвердить постоянный HTTPS runtime для Speech/Memory/Chat Gateway, настроить secrets вне Git, PostgreSQL/Qdrant persistence, monitoring, restart и backup/restore.
- Не считать APK выпускным/release без проверенной подписи, установки и smoke на устройстве.
- Автомобильную диагностику пока не разрабатывать.

## Дополнительная проверка объединённого Android-кандидата

На свежем дереве main + voice/chat/history + WSS auth + Android resource/backup hardening выполнен полный локальный Android build:
- Android unit tests: 208 passed, failures/errors/skipped — 0.
- Gradle :app:assembleDebug — SUCCESS; :app:assembleDebugAndroidTest — SUCCESS; :app:lintDebug — SUCCESS.
- Lint: 154 Warning, 0 Error/Fatal.
- FILE_MANIFEST check и git diff --check — SUCCESS.
- Debug APK: 34 814 575 байт; SHA-256: 07b5997fddb35806960d48d29bee91fba6e95ddac9b3f9d1fa4979c8ae3f4945.
- APK Signature Scheme v2 verified; debug signer certificate SHA-256: 4628d6f379a363d37eeea2bc8526efafa86f6de12b7fc2087b764ec8b36848b9.
- AndroidTest APK успешно собран (626 971 байт). Connected instrumentation не запускался; debug APK не является release APK.

## Стабилизация тестов optional ML preflight

В интеграционную ветку перенесены тестовые изменения из PR #566: тесты DPO/preflight явно подменяют optional package discovery и импорт PyTorch/TRL. Проверка не зависит от того, установлены ли ML runtime wheels на gateway-only CI runner.
- compileall для training_engine — SUCCESS.
- training_engine/tests + synthetic trajectory tests — 71 passed, 5 subtests passed.
- Остались 2 предупреждения SWIG DeprecationWarning; ошибок тестов нет.
- Это тестовая стабилизация; она не устанавливает PyTorch/TRL и не заявляет готовность production DPO inference/training.

## Python suite и статус connected instrumentation

После переноса из PR #566 тестов optional ML preflight повторно прошёл полный Python набор проекта:
- pytest -q: 886 passed, 128 subtests passed, 1 предупреждение Starlette/httpx deprecation.
- training_engine/tests + synthetic trajectory tests: 71 passed, 5 subtests passed.
- compileall для training_engine, FILE_MANIFEST check и git diff --check — SUCCESS.

Connected Android instrumentation запускалась на AVD API 35, но не завершилась успешно: Android вернул INSTRUMENTATION_FAILED, затем package uninstall завершился DELETE_FAILED_INTERNAL_ERROR. В system_server logcat присутствовали длительные PackageManager lock/contention и исчезновение target package во время install/uninstall. На том же AVD в это время параллельно выполнялись другие Android jobs. Результат instrumentation считается INCONCLUSIVE/NOT PASSED; требуется повторный изолированный запуск, когда AVD не занят другими процессами.
