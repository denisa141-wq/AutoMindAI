# AutoMindAI — общий список задач

Обновлено: 2027-01-01. Статус `Готова` означает завершённую проверку указанного объёма, а не обязательно production readiness.

| ID | Направление | Задача | Приоритет | Статус | Критерий завершения / следующий шаг |
|---|---|---|---|---|---|
| AM-001 | APK / Android | Интегрировать voice, general chat, history и WSS auth поверх актуального main | P0 | Локальная сборка и Python tests пройдены; instrumentation/CI ожидаются | 208 Android unit tests; assembleDebug, assembleDebugAndroidTest, lintDebug; 886 Python tests + 128 subtests; connected instrumentation завершилась INSTRUMENTATION_FAILED из-за PackageManager contention на общем AVD — повторить изолированно |
| AM-002 | APK | Собрать воспроизводимый debug/release APK | P0 | Debug APK готов на локальном integration head | Debug APK 34 814 575 байт, v2 signature verified; connected instrumentation не прошла из-за общей AVD PackageManager contention; повторить в изолированном окружении и проверить voice на физическом устройстве; release signing отдельно |
| AM-003 | Chat | Текстовый общий AI chat и история | P0 | В работе | Shared general prompt и SQLite history в интеграционной ветке; проверить live provider, восстановление истории и Chat Gateway endpoint на устройстве |
| AM-004 | Voice | Сквозной микрофон → STT → AI → TTS → playback | P0 | В работе | Код Android STT/TTS fallback есть; нужны production HTTPS Speech Gateway, credentials/models и успешная проверка физического микрофона/динамика |
| AM-005 | Avatar | Согласовать 2D/3D avatar state и renderer lifecycle | P1 | На проверке | 16/16 Python avatar contract tests; нужен visual/device/GPU smoke |
| AM-006 | Avatar | Подключить точные production phoneme/viseme timestamps | P1 | Открыта | Передать реальные timing/alignment от TTS к 2D/3D mouth channels; не подменять waveform envelope точной phoneme sync |
| AM-007 | WebSocket | Реальный server-side WSS endpoint, identity, token validation/revocation | P1 | Заблокирована | Android-клиент реализован в кандидате; требуется совместимый Gateway endpoint и end-to-end auth тест |
| AM-008 | Backend | Chat Gateway | P1 | Готова (код/тесты) | PR #553 слит; 65 локальных gateway tests passed; следующий шаг — production HTTPS deployment и реальный provider test |
| AM-009 | Backend | Speech/Memory runtime, PostgreSQL, Qdrant, persistence | P0 | Заблокирована | На доступном DSW runtime сервисов нет; требуется постоянный хост, secrets, volumes, health/readiness и restore drill |
| AM-010 | Learning | Holdout leakage, DPO runtime readiness, training preflight | P1 | Готова (код/тестовая стабилизация) | PR #554 слит; deterministic optional-ML tests; training suite 71 passed + 5 subtests, полный Python suite 886 passed + 128 subtests; production SFT/DPO run ещё не подтверждён |
| AM-011 | DevAgent | Candidate Snapshot/Patch Verifier | P1 | Готова (базовый PR) | DevAgent PR #98 слит, Linux/Windows checks passed; требуется end-to-end integration с актуальным main |
| AM-012 | Background voice | Служба микрофона в фоне / Android foreground service | P2 | Открыта | PR #559 закрыт без merge как устаревшая stacked ветка; повторно перебазировать и проверить permissions, notification Stop и single AudioRecord owner |
| AM-013 | Infrastructure | Активировать Termalin backup и проверить restore | P0 | Заблокирована | Draft требует подтверждения владельца; после активации выполнить архив + restore drill |
| AM-014 | Release | Выполнить физический device acceptance и подготовить release APK | P0 | Открыта | Установка, permissions, chat, voice, history, avatar, crash-free restart и подпись на финальном commit |

## Правила интеграции
- Сливать только актуальный PR head без конфликтов и после успешных обязательных CI checks; повторно читать main и PR перед merge.
- Сохранять исходные ветки и локальные worktree; не выполнять destructive reset/clean.
- Секреты и production `.env` не помещать в GitHub; provider API key хранить только в server-side secret store.
- Не считать mock tests или собранный instrumentation APK доказательством live runtime/device readiness.
- Автомобильную диагностику не разрабатывать в текущем этапе.
