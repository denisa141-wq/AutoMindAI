# AutoMindAI — общий список задач

Обновлено: 2027-01-01. Автомобильная диагностика исключена из текущего этапа.

| ID | Направление | Задача | Приоритет | Статус | Ветка/PR | Проверка / блокер |
|---|---|---|---|---|---|---|
| AM-001 | APK | Завершить Android APK CI, проверить APK artifact, подпись, ABI и установку | P0 | На проверке | main / PR #539 merged | Main APK build и 198 unit tests passed; signature v2/zipalign passed; CI ещё ожидает завершения |
| AM-002 | APK | Проверить cold start, навигацию, process death, permissions и восстановление | P0 | Заблокирована | — | Нет физического Android; на Termalin отсутствует KVM, TCG emulator не завершил boot |
| AM-003 | Chat | Проверить локальный GGUF runtime и fallback AI providers | P0 | Открыта | main | Нужен реальный запрос на Android; компиляция не доказывает runtime inference |
| AM-004 | Chat | Проверить историю диалога, отмену, тайм-ауты и ошибки провайдера | P0 | Открыта | main | Нужны Android runtime tests |
| AM-005 | Voice | Проверить цепочку микрофон → STT → AI → TTS → playback | P0 | На проверке | main / PR #539 merged | TTS recovery исправлен; нужен реальный audio E2E |
| AM-006 | Voice | Проверить повторное прослушивание после ошибки STT/TTS и после отмены | P0 | На проверке | PR #539 merged | 198 Android unit tests прошли; device instrumentation ещё не выполнен |
| AM-007 | Avatar | Проверить 2D portrait и общий state contract | P0 | На проверке | main | Contract tests и Android unit tests пройдены; UI runtime не проверен |
| AM-008 | Avatar | Проверить Filament MHR загрузку, morph targets, lifecycle и thermal throttling | P0 | На проверке | main | APK компилируется; нужен GPU/device test |
| AM-009 | Avatar | Подключить реальные phoneme/viseme timestamps к lip-sync | P1 | Открыта | — | Точный lip-sync end-to-end не подтверждён |
| AM-010 | Avatar | Проверить Bevy preview и интеграцию с общим состоянием | P1 | Открыта | — | Bevy остаётся экспериментальным отдельным экраном |
| AM-011 | DevAgent | Сверить локальные 3 commit с актуальным GitHub main | P1 | Заблокирована | AutoMindAI-DevAgent | CMake build и CTest 26/26 passed; приватный git fetch не авторизован, удалённая ветка содержит более новые аналогичные изменения |
| AM-012 | DevAgent | Продолжить runtime Rust Evolution audit pipeline | P1 | Открыта | Issue #54 | Начинать с read-only audit; source mutation остаётся gated |
| AM-013 | Backend | Развернуть Speech Gateway и проверить health/auth/STT/TTS | P1 | Заблокирована | — | Unit suite 9/9 passed; Docker и live service отсутствуют |
| AM-014 | Memory | Развернуть PostgreSQL/Qdrant и проверить outbox/reconciliation/retrieval | P1 | Заблокирована | — | Unit suite 34/34 passed; live database runtime не подтверждён |
| AM-015 | API | Проверить REST, WebSocket, TLS, bearer auth и reconnect | P1 | Открыта | — | Нужны доступные backend services |
| AM-016 | Integration | Согласовать версии Android, Speech, Memory, Avatar Relay и DevAgent contracts | P1 | Открыта | — | После runtime проверки сервисов |
| AM-017 | GitHub | Проверить обязательные CI после merge PR #539 и PR #560 | P0 | На проверке | PR #560 | Не сливать PR #560 до зелёных checks; main workflows тоже ожидают runner |
| AM-018 | Server | Сохранить резервные копии и незакоммиченные изменения | P0 | На проверке | Termalin recovery-snapshots | 3 git bundle прошли verify, patch/archive сохранены; daily backup draft ожидает подтверждения |
| AM-019 | Docs | Добавить PROJECT_STATE, TASKS и CHANGELOG в репозиторий | P1 | На проверке | PR #547 | Документационные файлы добавлены, PR mergeable |
| AM-020 | Tests | Выполнить основной Python suite на актуальном main | P1 | В работе | main c9ddc7a | На main 874 passed / 2 stale contract failures; PR #560 исправляет |
| AM-021 | Tests | Выполнить Memory/Speech Gateway unit suites | P1 | Готова | main | Memory 34/34, Speech 9/9 passed; live runtime остаётся открытым |
| AM-022 | Android | Устранить voice UI lint regressions и добавить legacy backup rules | P1 | На проверке | PR #560 | Candidate APK registry validation passed; 141 warnings против 159 на main, 0 errors; CI ожидает |
| AM-023 | Android | Выполнить connectedDebugAndroidTest на совместимом runner | P0 | На проверке | PR #560 | Instrumentation APK собран; локальный emulator не загрузился без KVM; GitHub CI ожидает |
| AM-024 | Android | Проверить установку и реальный голосовой/аватарный E2E на физическом устройстве | P0 | Заблокирована | — | Требуется Android с микрофоном, аудиовыходом и GPU |

## Правила ведения

- Перед добавлением задачи проверять дубликаты.
- Переводить задачу в «Готова» только после фактического теста.
- Записывать точный commit, PR, workflow run и результат.
- Не смешивать Android runtime, серверный backend и desktop/UE5 проверки.
- Не выполнять force push, reset или очистку незакоммиченных рабочих каталогов.
