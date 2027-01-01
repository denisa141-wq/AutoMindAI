# AutoMindAI — журнал изменений

Записи идут в обратном хронологическом порядке. Отмечаются только фактически выполненные операции.

## История

### 2027-01-01 — PR #560: Android voice lint cleanup и исправление stale tests
- **Направление:** Android / Voice / Avatar / tests.
- **Ветка / PR:** `fix/android-voice-lint-cleanup-20270101`, [PR #560](https://github.com/denisa141-wq/AutoMindAI/pull/560).
- **Изменения:** 13 новых voice/status строк вынесены в Android resources; добавлены legacy full-backup exclusions при сохранении allowBackup=false; исправлены 2 устаревшие Python source-contract проверки; добавлен тест resources/backup contract; обновлён FILE_MANIFEST.
- **Проверки:** root Python suite 876 passed, 1 warning, 128 subtests; Android unit tests 198 passed; assembleDebug и assembleDebugAndroidTest successful; lint 0 errors, 141 warnings (на post-PR #539 main было 159); FILE_MANIFEST check и git diff --check passed.
- **Artifact:** `verifyAndPublishDebugApkArtifact` passed для head `95171f8`; APK 34,798,651 bytes, SHA-256 `e15f99a58c152245430a88bd8981b15f97ecc319e498b63aefaa60c2b9e4a69f`; signature v2/zipalign verified.
- **CI:** PR #560 checks ожидают GitHub runner. В main не слит.
- **Следующий шаг:** дождаться обязательных CI и review.

### 2027-01-01 — PR #539 merged, main Android build перепроверен
- **Направление:** Android / Chat / Voice / Avatar.
- **PR:** [#539](https://github.com/denisa141-wq/AutoMindAI/pull/539), merge commit `20fc3fa60a5c9878484359d864296c9c330cec41`. Слияние произошло внешним участником/процессом, не этой сессией.
- **Проверки после merge:** Android unit tests 198 passed; `:app:assembleDebug`, `:app:assembleDebugAndroidTest` и `verifyAndPublishDebugApkArtifact` successful.
- **APK:** 34,790,798 bytes; SHA-256 `17f48d18ba1534bbddab665649ffce17183b759ef4715523092bc4d4050be738`; signature v2 и zipalign verified.
- **Ограничения:** connected instrumentation не выполнен, потому что Termalin host не поддерживает KVM/VMX/SVM; физическое Android-устройство не проверялось. CI runs на момент последней проверки ожидали runner.
- **Обнаруженные regressions:** main Python suite имел 2 устаревшие contract assertions; Android lint вырос до 159 warnings. Исправления находятся в PR #560.

### 2027-01-01 — серверные и проектные unit-тесты
- **Направление:** DevAgent / Backend / Memory / Speech.
- **Проверки:** основной Python suite до merge PR #539 — 865 passed, 1 warning, 128 subtests; Memory Gateway — 34 passed; Speech Gateway — 9 passed; DevAgent CMake build — success, CTest — 26/26 passed.
- **Ограничения:** gateway unit tests используют mocks; PostgreSQL/Qdrant/Speech runtime не развёрнуты.
- **Следующий шаг:** live gateway deployment и end-to-end tests после подготовки серверной среды.

### 2027-01-01 — повторный аудит GitHub и Termalin
- **Направление:** инфраструктура / GitHub / резервное копирование.
- **Результат:** Termalin подключён; основной checkout отстаёт от GitHub main на 61 commit и содержит 13 modified tracked files + 14 untracked entries. Рабочие файлы не сбрасывались.
- **Резервирование:** созданы patch/archive snapshots и три Git bundles; все bundles прошли `git bundle verify`.
- **Автоматические backups:** создан daily backup draft Termalin с keep_last=7; расписание не активно до подтверждения владельцем.
- **Следующий шаг:** подтвердить backup draft и продолжить синхронизацию только после проверки diff.

