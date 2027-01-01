# AutoMindAI — общий список задач

Обновлено: 2027-01-02. Автомобильная диагностика исключена из текущего этапа.

| ID | Направление | Задача | Приоритет | Статус | Ветка / PR | Проверка / блокер |
|---|---|---|---|---|---|---|
| AM-001 | APK | Завершить Android CI, проверить APK, ABI, подпись и установку | P0 | На проверке | PR #570 | Exact head 3cd23e2: 221 Android tests passed; CMake arm64-v8a + x86_64; assembleDebug/lintDebug BUILD SUCCESSFUL; APK 34,851,763 bytes, SHA-256 c26675a9…a1b82943; zipalign + Signature v2 verified; lint 0 errors/154 warnings; GitHub Actions pending |
| AM-002 | APK | Проверить cold start, permissions, process death и reboot на устройстве | P0 | Заблокирована | — | Нет физического Android; Termalin без KVM |
| AM-003 | Chat | Подключить Android к authenticated Chat Gateway | P0 | На проверке | PR #570 | Local → authenticated Chat Gateway → direct cloud fallback; 221 Android tests and 34 source contracts pass; live provider ещё не развёрнут |
| AM-004 | Chat | Сохранять историю диалога зашифрованно и дать очистку контекста | P0 | На проверке | PR #570 | Android Keystore AES-GCM; codec tests passed |
| AM-005 | Voice | Проверить микрофон → STT → AI → TTS → playback | P0 | Открыта | PR #570 / main | Process-scoped release gate обрабатывает поздний ResultReceiver после Activity teardown; реальный audio E2E не выполнен |
| AM-006 | Voice | Реальное потоковое TTS, cancellation и backpressure | P1 | Открыта | — | Qwen worker сейчас возвращает полную waveform до playback |
| AM-007 | Avatar | Проверить 2D portrait и state contract на Android | P0 | Локальная интеграция прошла; CI pending | PR #574 stacked на PR #570 | Combined Android 230/230, Python 895 passed, Gateway 65/65; физическое устройство/3D GPU ещё не проверены |
| AM-008 | Avatar | Проверить Filament MHR, morph targets, GPU и lifecycle | P0 | Заблокирована | PR #574 / физическое устройство | Код собирается; emulator MINIMAL корректно остаётся в 2D; физический GPU/runtime test не выполнен |
| AM-009 | Avatar | Проверить phoneme/viseme lip-sync с реальной речью | P1 | Частично реализована | PR #574 | PCM RMS envelope связан с playback и jaw/2D mouth; phoneme/viseme alignment и физический audio E2E ещё не реализованы |
| AM-010 | Avatar | Проверить Bevy preview и общий state contract | P1 | Открыта | main | Bevy preview остаётся отдельным экспериментальным экраном |
| AM-011 | DevAgent | Сверить локальные commits с актуальным GitHub main | P1 | Открыта | AutoMindAI-DevAgent | CMake/CTest 26/26 passed; local HEAD 7e2f036, GitHub main 009d58; требуется safe ancestry/content comparison |
| AM-012 | DevAgent | Продолжить read-only Rust Evolution audit pipeline | P1 | Открыта | Issue #54 | Source mutation gated до trust/QA/approval |
| AM-013 | Speech | Развернуть Speech Gateway и проверить live STT/TTS | P1 | Заблокирована | — | Unit suite 9/9; service и model runtime не развёрнуты |
| AM-014 | Memory | Развернуть PostgreSQL/Qdrant и проверить outbox/reconciliation | P1 | Заблокирована | — | Unit suite 34/34; live DB runtime отсутствует |
| AM-015 | API | Проверить REST, WebSocket, TLS, bearer auth и reconnect | P1 | Открыта | main / PR #570 | Unit/contract tests есть; live reverse proxy/auth pending |
| AM-016 | Integration | Проверить Android ↔ Chat/Speech/Memory/Avatar/DevAgent contracts | P1 | Открыта | PR #570 | После deploy gateway services и device tests |
| AM-017 | GitHub | Получить зелёные обязательные CI checks и review PR #570 | P0 | На проверке | PR #570 | Exact head 3cd23e2: девять Actions созданы (Qt/MHR/Training/Inventory/Gateway/Avatar/Android APK/Instrumentation/CI); все queued/pending, runner не назначен; main branch unprotected |
| AM-018 | Server | Сохранить незакоммиченные изменения и включить backup | P0 | На проверке | Termalin | Patch/archive/3 bundles сохранены; daily backup draft ожидает подтверждения |
| AM-019 | Docs | Добавить PROJECT_STATE, TASKS и CHANGELOG в репозиторий | P1 | Готова | PR #571 merged | Документы добавлены в main commit e726a23; FILE_MANIFEST paths уже были актуальны |
| AM-020 | Tests | Держать root Python suite зелёным | P0 | Готова локально | PR #570 | Exact head 3cd23e2: 895 passed, 2 warnings, 128 subtests; 34 focused Android/chat/voice contracts; GitHub CI ещё требуется |
| AM-021 | Tests | Gateway unit suites | P1 | Готова | main | Chat 22/22, Memory 34/34, Speech 9/9; server/run_tests.py 65/65 |
| AM-022 | Android | Устранить voice UI lint regressions и добавить legacy backup rules | P1 | На проверке | PR #570 | 141 warnings против 159 на main, 0 errors |
| AM-023 | Android | Выполнить connectedDebugAndroidTest на совместимом runner | P0 | Заблокирована | PR #570 | Предыдущие AVD: PackageManager installPackageLI/freeStorage failures под TCG; новый Termalin node без /dev/kvm и GitHub instrumentation runner ещё queued; физическое устройство не подключено |
| AM-024 | Android | Установить APK и проверить голос/аватар на физическом устройстве | P0 | Заблокирована | — | Android device не подключён |
| AM-025 | Chat | Проверить реальный upstream provider через Chat Gateway | P0 | Заблокирована | PR #570 | Нужны deployed gateway, TLS и credentials; не использовать dummy credentials как доказательство |
| AM-026 | Backend | Развернуть Chat Gateway за TLS reverse proxy | P1 | Открыта | main | 22 unit tests и local dummy-config smoke test passed; production service/provider не запущен |
| AM-027 | Integration | Сверить локальную MHR/Bevy ветку с актуальным main | P1 | Готова | integration/android-mhr3d-bevy-on-main-20270101 | После replay на актуальный main исходники совпали; единственный лишний файл — generated `.so`, оставлен вне Git по текущей CI policy; отдельный PR не нужен |
| AM-028 | Android | Повторно выполнить unit tests, APK build и lint на Termalin | P0 | Готова | PR #570 head 3cd23e2 / Termalin | 221 Android tests passed; assembleDebug for arm64-v8a + x86_64; lint 0 errors/154 warnings; APK 34,851,763 bytes; zipalign + Signature v2 verified |

| AM-029 | Voice | Добавить foreground background-voice service с безопасным mic handoff и уведомлением STOP | P0 | На проверке | PR #570 | Release barrier waits for SpeechRecognizer callback and AudioRecord.release(); timeout fails closed after 2.5 s; late ResultReceiver gate ordering covered by source contract; 34/34 focused contracts passed; GitHub CI pending; physical device audio E2E required |

| AM-030 | GitHub | Интегрировать PR #574 поверх изменений PR #570 и повторить регрессию | P0 | Локально выполнено; ожидает push/CI | fix/android-avatar-runtime-20270101 / PR #574 | Исправлен обязательный Qwen TTS callback mismatch; combined Gradle/Python/Gateway suites прошли; требуется GitHub Actions на новом SHA |
| AM-031 | Android | Повторить чистую сборку avatar PR на объединённой ветке | P0 | Готова локально; CI pending | PR #574 stacked на PR #570 | Combined: 230/230 JUnit, assembleDebug/native arm64-v8a+x86_64, lint 0 errors/154 warnings, APK SHA-256 recorded in CHANGELOG_RU.md |

## Правила ведения

- Не отмечать задачу готовой только по наличию исходников или успешной компиляции.
- Для каждой завершённой задачи фиксировать commit, PR, workflow run и точный результат.
- Не переносить server changes без сравнения с GitHub.
- Не выполнять force push, reset или очистку незакоммиченных файлов.
- Не добавлять автомобильную диагностику до отдельного решения.
