# AutoMindAI — общий список задач

Обновлено: 2027-01-01. Автомобильная диагностика исключена из текущего этапа.

Статусы: `Открыта`, `В работе`, `На проверке`, `Заблокирована`, `Готова`.

| ID | Направление | Задача | Приоритет | Статус | Ветка/PR | Проверка / блокер |
|---|---|---|---|---|---|---|
| AM-001 | APK | Завершить Android APK CI, проверить APK artifact, подпись, ABI и установку | P0 | На проверке | PR #539 | Локальный Gradle build и 193 unit tests passed; APK signature v2/zipalign passed; ждём CI instrumentation |
| AM-002 | APK | Проверить cold start, навигацию, process death, permissions и восстановление | P0 | Заблокирована | PR #539 | Нет физического Android; на Termalin отсутствует KVM, TCG emulator не завершил boot |
| AM-003 | Chat | Проверить локальный GGUF runtime и fallback AI providers | P0 | Открыта | PR #539 | Нужны Gradle unit tests и реальный Android запрос |
| AM-004 | Chat | Проверить историю диалога, отмену, тайм-ауты и ошибки провайдера | P0 | Открыта | PR #539 | Нужны Android tests |
| AM-005 | Voice | Проверить цепочку микрофон → STT → AI → TTS → playback | P0 | На проверке | PR #539 | В коде есть SpeechRecognizer, Faster-Whisper gateway и Qwen3/Android TTS; реальный E2E не подтверждён |
| AM-006 | Voice | Проверить повторное прослушивание после ошибки STT/TTS и после отмены | P0 | В работе | PR #539 | Добавлено восстановление после TTS error; CI ожидает завершения |
| AM-007 | Avatar | Проверить 2D portrait/GIF и общие состояния аватара | P0 | На проверке | PR #539 | Contract tests 15/15 прошли вручную; Android UI не проверен |
| AM-008 | Avatar | Проверить Filament MHR загрузку, morph targets, lifecycle и thermal throttling | P0 | На проверке | PR #539 | Нужны Android APK/instrumentation и устройство с GPU |
| AM-009 | Avatar | Подключить реальные phoneme/viseme timestamps к lip-sync | P1 | Открыта | — | Сейчас есть ограниченный morph/speech envelope; точный lip-sync не подтверждён |
| AM-010 | Avatar | Проверить Bevy preview и его интеграцию с общим состоянием | P1 | Открыта | — | Bevy остаётся экспериментальным отдельным экраном |
| AM-011 | DevAgent | Сверить локальные 3 commit с актуальным GitHub main и подготовить безопасный перенос | P1 | Заблокирована | AutoMindAI-DevAgent | Локальная CMake build и CTest 26/26 passed; приватный git fetch не авторизован, удалённая ветка содержит более новые похожие изменения |
| AM-012 | DevAgent | Продолжить runtime Rust Evolution audit pipeline | P1 | Открыта | Issue #54 | Сначала read-only audit, source mutation остаётся gated |
| AM-013 | Backend | Подготовить среду для Speech Gateway и проверить health/auth/STT/TTS | P1 | Заблокирована | — | Unit suite 9/9 passed; на Termalin нет Docker и runtime service, реальный STT/TTS не запущен |
| AM-014 | Memory | Проверить PostgreSQL, Qdrant, outbox retries, reconciliation и retrieval | P1 | Заблокирована | — | Unit suite 34/34 passed; PostgreSQL/Qdrant runtime не подтверждён |
| AM-015 | API | Проверить REST, WebSocket, TLS, bearer auth и reconnect | P1 | Открыта | — | Нужны доступные backend services |
| AM-016 | Integration | Согласовать версии Android, Speech, Memory, Avatar Relay и DevAgent contracts | P1 | Открыта | — | После runtime проверки сервисов |
| AM-017 | GitHub | Дождаться CI PR #539 и закрыть найденные regressions | P0 | На проверке | PR #539 | Локальный APK build успешен; GitHub Android APK/instrumentation/avatar/Qt/MHR jobs ожидают runner; не сливать до зелёных checks |
| AM-018 | Server | Сохранить резервные копии и не терять незакоммиченные изменения | P0 | На проверке | Termalin recovery-snapshots | 3 git bundle прошли verify, patch/archive сохранены; daily backup draft ожидает подтверждения владельца |
| AM-019 | Docs | Добавить актуальные PROJECT_STATE, TASKS и CHANGELOG в репозиторий | P1 | На проверке | PR #547 | Документационные файлы добавлены; ждут CI/review |
| AM-020 | Tests | Выполнить основной Python suite на чистом main worktree | P1 | Готова | main ff4bd5a | 865 passed, 1 warning, 128 subtests passed |
| AM-021 | Tests | Выполнить Memory/Speech Gateway unit suites | P1 | Готова | main ff4bd5a | Memory 34/34, Speech 9/9 passed; runtime integration остаётся открытой |
| AM-022 | Android | Устранить 13 новых SetTextI18n lint warnings в voice UI | P2 | Открыта | PR #539 | Lint прошёл без ошибок, но PR имеет 158 warnings против 145 на main; вынести строки в resources |
| AM-023 | Android | Выполнить connectedDebugAndroidTest на совместимом runner | P0 | На проверке | PR #539 | Локальный emulator не загрузился без KVM; GitHub Actions instrumentation ожидает runner |
| AM-024 | Android | Проверить установку и реальный голосовой/аватарный E2E на физическом устройстве | P0 | Заблокирована | — | Требуется физический Android с микрофоном, аудиовыходом и GPU |

## Правила ведения

- Перед добавлением задачи проверить дубликаты.
- Переводить задачу в `Готова` только после фактического теста.
- Записывать точный commit, PR, workflow run и результат.
- Не смешивать Android runtime, серверный backend и desktop/UE5 проверки.
- Не выполнять force push, reset или очистку незакоммиченных рабочих каталогов.
