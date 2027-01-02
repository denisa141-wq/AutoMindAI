# AutoMindAI — общий список задач

Обновлено: 2027-01-02 после merge PR #622 и интеграции Android PR #621 (base main e39106d). Автомобильная диагностика исключена из текущего этапа.

| ID | Направление | Задача | Приоритет | Статус | Ветка / PR | Проверка / блокер |
|---|---|---|---|---|---|---|
| AM-001 | APK | Поддерживать воспроизводимую сборку Android APK и проверку подписи | P0 | Debug validation APK проверен; полный local-first APK с Qwen GGUF pending | PR #621 / main e39106d | 280 Android tests; assembleDebug + lintDebug successful; CMake arm64-v8a/x86_64; APK 35,243,658 bytes, SHA-256 160f620c…eb02a1; zipalign + v2 signature verified; GGUF отсутствует |
| AM-002 | APK | Проверить cold start, permissions, process death и reboot на устройстве | P0 | Заблокирована | — | Нет физического Android; Termalin без KVM |
| AM-003 | Chat | Проверить Android local-only chat и локальную память | P0 | Код merged; физический device E2E pending | main / PR #577 merged | Qwen3 0.6B local-first; локальная память подключена; сетевой fallback основного мобильного чата выключен |
| AM-004 | Chat | Сохранять историю диалога зашифрованно и дать очистку контекста | P0 | Готово локально и merged | main / PR #570 merged | Android Keystore AES-GCM; codec tests passed; clear-context action implemented |
| AM-005 | Voice | Проверить микрофон → локальный STT → AI → TTS → playback | P0 | On-device STT merged; физический audio E2E pending | main / PR #577 merged | SpeechRecognizer API 31+ и системный офлайн-пакет русского языка; сетевой STT fallback выключен; background voice gated до local Qwen integration |
| AM-006 | Voice | Реальное потоковое TTS, cancellation и backpressure | P1 | Cancellation/backpressure и fallback feedback интегрированы в PR #621; true streaming pending | PR #621 head e94d95f | 280 Android tests pass; 1 active + 1 pending; active OkHttp calls cancellable; localized Qwen3 error status + Android TTS fallback |
| AM-007 | Avatar | Проверить 2D portrait и общий state contract | P0 | Natural gaze + explicit centre gaze fix integrated; physical visual check pending | main / PR #615/#620; PR #621 carries latest main | 280 Android tests pass; explicit centre gaze suppresses ambient saccades; physical device check pending |
| AM-008 | Avatar | Проверить Filament MHR, morph targets, GPU и lifecycle | P0 | Natural gaze, blink easing and first-idle timer integrated; physical GPU pending | main / PR #615/#618/#620; PR #621 carries latest main | 280 Android tests pass; CMake arm64-v8a/x86_64; physical Filament/GPU visual validation required |
| AM-009 | Avatar | Проверить phoneme/viseme lip-sync с реальной речью | P1 | Частично реализована | PR #574 | PCM RMS envelope связан с playback и jaw/2D mouth; phoneme/viseme alignment и физический audio E2E ещё не реализованы |
| AM-010 | Avatar | Проверить Bevy preview и общий state contract | P1 | Открыта | main | Bevy preview остаётся отдельным экспериментальным экраном |
| AM-011 | DevAgent | Поддерживать parity standalone и embedded DevAgent без копирования расходящихся файлов | P1 | В работе | AutoMindAI + AutoMindAI-DevAgent / PR #100 merged | Standalone main `c1c75e6`, PR #100 merged, C++ CI run 53175640033 success; API/tree parity требует отдельной сверки; local private clone недоступен без credentials |
| AM-012 | DevAgent | Продолжить read-only Rust Evolution audit pipeline | P1 | Открыта | Issue #54 | Source mutation gated до trust/QA/approval |
| AM-013 | Speech | Развернуть Speech Gateway и проверить live STT/TTS | P1 | Заблокирована | — | Unit suite 9/9; service и model runtime не развёрнуты |
| AM-014 | Memory | Развернуть PostgreSQL/Qdrant и проверить outbox/reconciliation | P1 | Заблокирована | — | Unit suite 34/34; live DB runtime отсутствует |
| AM-015 | API | Проверить REST, WebSocket, TLS, bearer auth и reconnect | P1 | Открыта | main / PR #570 | Unit/contract tests есть; live reverse proxy/auth pending |
| AM-016 | Integration | Проверить Android ↔ Chat/Speech/Memory/Avatar/DevAgent contracts | P1 | Открыта | PR #570 | После deploy gateway services и device tests |
| AM-017 | GitHub | Поддерживать зелёный CI и синхронизировать main | P0 | PR #621 — canonical integration PR; #619/#625/#626/#627 superseded; #623/#624 остаются открыты | main e39106d / PR #621 head e94d95f | 951 Python + 128 subtests; 280 Android tests; local Gradle build success; GitHub CI/model-bundle checks pending |
| AM-018 | Server | Сохранить незакоммиченные изменения и включить backup | P0 | На проверке | Termalin | Patch/archive/3 bundles сохранены; daily backup draft ожидает подтверждения |
| AM-019 | Docs | Добавить PROJECT_STATE, TASKS и CHANGELOG в репозиторий | P1 | Готова | PR #571 merged | Документы добавлены в main commit e726a23; FILE_MANIFEST paths уже были актуальны |
| AM-020 | Tests | Держать root Python suite зелёным | P0 | Готова локально на PR #577 | PR #577 | Root Python 895 passed, 2 warnings, 128 subtests; FILE_MANIFEST current; Android/Qt theme parity passed |
| AM-021 | Tests | Gateway unit suites | P1 | Готова | main | Chat 22/22, Memory 34/34, Speech 9/9; server/run_tests.py 65/65 |
| AM-022 | Android | Устранить voice UI lint regressions и добавить legacy backup rules | P1 | Готова | PR #570 merged | Обновления strings/resources и backup rules включены в main |
| AM-023 | Android | Выполнить connectedDebugAndroidTest на совместимом runner | P0 | Emulator instrumentation для PR #615 пройдена | PR #615 merged | GitHub Actions run 53334385728 success; physical-device verification remains separate |
| AM-024 | Android | Установить APK и проверить голос/аватар на физическом устройстве | P0 | Заблокирована | — | Android device не подключён |
| AM-025 | Chat | Проверить реальный upstream provider через Chat Gateway | P0 | Заблокирована | PR #570 | Нужны deployed gateway, TLS и credentials; не использовать dummy credentials как доказательство |
| AM-026 | Backend | Развернуть Chat Gateway за TLS reverse proxy | P1 | Открыта | main | 22 unit tests и local dummy-config smoke test passed; production service/provider не запущен |
| AM-027 | Integration | Сверить локальную MHR/Bevy ветку с актуальным main | P1 | Готова | integration/android-mhr3d-bevy-on-main-20270101 | После replay на актуальный main исходники совпали; единственный лишний файл — generated `.so`, оставлен вне Git по текущей CI policy; отдельный PR не нужен |
| AM-028 | Android | Повторно выполнить unit tests, APK build и lint на Termalin | P0 | Готова | PR #570 head ada6698 / Termalin | 221 Android JUnit passed; 10/10 connected instrumentation; assembleDebug arm64-v8a + x86_64; lint 0 errors/154 warnings; APK 34,851,763 bytes; zipalign + Signature v2 verified |

| AM-029 | Voice | Добавить foreground background-voice service с безопасным mic handoff и уведомлением STOP | P0 | На проверке | PR #570 | Release barrier waits for SpeechRecognizer callback and AudioRecord.release(); timeout fails closed after 2.5 s; late ResultReceiver gate ordering covered by source contract; 34/34 focused contracts passed; GitHub CI pending; physical device audio E2E required |

| AM-030 | GitHub | Перенести PR #574 поверх актуального main после merge #570 | P0 | Готова | PR #574 merged | Main merge commit a2f530b2666c4a1965429a54680ccceff326542a |
| AM-031 | Android | Повторить чистую сборку avatar PR на объединённой ветке | P0 | Готово и merged; combined instrumentation pending | main / PR #574 merged | 230/230 JUnit, Gradle build/APK/AndroidTest APK, native ABI, lint 0 errors; AVD PackageManager hang during final install rerun; base PR #570 instrumentation 10/10 |
| AM-034 | DevAgent | Проверить embedded local-model proposal/candidate/Build-Test pipeline и уточнить sandbox release gates | P1 | Локальная проверка готова; production gates открыты | main `8bc289b` | CMake Release + local LLM PASS; CTest 30 PASS / 1 Landlock-only SKIP; ChrootSeccomp Build/Test positive path PASS under root; production helper/systemd and read-only GitHub adapter not implemented |

## Правила ведения

- Не отмечать задачу готовой только по наличию исходников или успешной компиляции.
- Для каждой завершённой задачи фиксировать commit, PR, workflow run и точный результат.
- Не переносить server changes без сравнения с GitHub.
- Не выполнять force push, reset или очистку незакоммиченных файлов.
- Не добавлять автомобильную диагностику до отдельного решения.

## Обновление 2027-01-01 — PR #577 и синхронизация Termalin/GitHub

- Канонический Android-кандидат для проверки сейчас — открытый PR #577 (`fec766f311817282471c5edeaa52661c6ba9a07a`), поверх main `3b0265e7311f41827376a5d8f07202931847b98b`. Локальное дерево Termalin и GitHub branch совпадают по tree SHA `4904ebdec7c1da246e3c78b6c57d885c7c3a03d7`.
- Устранены CI blockers: terminal contamination в Kotlin EOF; пропущенный LocalSpeechRecognition в FILE_MANIFEST; Android API 31 NewApi lint; устаревшие проверки строк UI. Min SDK остался API 26.
- Android 230/230; Python 895 passed + 128 subtests; Gradle clean/build/test/lint/AndroidTest package successful; lint 0 errors / 11 warnings; APK signature v2 и zipalign verified.
- GitHub CI для head PR #577 на момент записи ещё queued/pending. PR не сливать в main до зелёных проверок. Физический голосовой E2E и финальный connected instrumentation остаются pending.

## Аватары — следующая итерация (2027-01-02)

- [x] Добавить детерминированные микросаккады взгляда для 2D Expressive и Filament MHR.
- [x] Сохранить приоритет явного gaze и выключить ambient gaze во время speaking/interrupted/error.
- [x] Исправить запуск таймера Filament для первого состояния idle и унифицировать resolver gaze для 2D/3D.
- [x] Прогнать Android unit tests, clean APK build и lint: 276 tests passed; lint 0 errors.
- [ ] Проверить MHR morph channels на реальном Android GPU и сверить визуальную симметрию глаз.
- [ ] Добавить сглаженный переход между явным gaze и idle gaze, если визуальные тесты подтвердят необходимость.

## Обновление 2027-01-02 — итог avatar/CI merge

- AM-032 (P0): общая ambient gaze policy для Android 2D/Filament 3D merged в PR #615; валидный явный gaze имеет приоритет, фоновые микросаккады ограничены и activity-gated.
- AM-033 (P0): Android APK workflow поддерживает validation-only debug build без release signing secret; публичная Release публикация остаётся gated до наличия стабильного signer. Изменение merged в PR #615.
- PR #614, #616 и #617 закрыты как дубли/замещённые PR #615.
- Локальная независимая Gradle проверка: 274 Android unit tests, assembleDebug, lintDebug, CMake arm64-v8a/x86_64; emulator instrumentation для canonical PR #615 — success. Полный общий CI run 53334385746 на момент обновления ещё выполнялся/ожидал runner.
- Открытая проверка: реальный Android GPU/Filament и визуальная симметрия глаз на физическом устройстве.


## Обновление 2027-01-02 — интеграция Android PR #621

- AM-001: debug validation APK собран и проверен подписью/zipalign, но GGUF не встроен; full offline APK ждёт bundled-model workflow.
- AM-006: cancellation/backpressure, localized TTS failure notification и Android TTS fallback включены в PR #621; true streaming waveform остаётся открытой задачей.
- AM-007/008: natural gaze, explicit centre gaze и first-idle timer включены; 280 Android unit tests проходят; физическая GPU/eye symmetry проверка pending.
- AM-017: PR #621 включает PR #619/#626/#627; дубли закрыты без удаления веток. Merge только после зелёных required GitHub checks и успешного full Qwen APK workflow.
