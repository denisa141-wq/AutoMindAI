# AutoMindAI — журнал изменений

Записи идут в обратном хронологическом порядке. Отмечаются только фактически выполненные операции.

## История

### 2027-01-01 — локальная Android APK сборка и проверка
- **Направление:** Android / APK / Voice / Avatar.
- **Ревизия:** PR #539 head `c3f2957593fc92ebb93232f77d35092bdd3d0b3b`.
- **Среда:** установлен JDK 17 и Android SDK 37 с NDK 27.2.12479018 и CMake 3.22.1.
- **Проверки:** `:app:testDebugUnitTest` и `:app:assembleDebug` — BUILD SUCCESSFUL; 193 unit tests passed. `:app:lintDebug` — BUILD SUCCESSFUL, 0 errors, 158 warnings (main baseline 145). `verifyAndPublishDebugApkArtifact` — BUILD SUCCESSFUL.
- **APK:** 0.4.0, 34,790,734 bytes; SHA-256 `58f7503610e75290bb51762fdbad467e6dcd60f367c2e4f7fc38badaeb149ac4`; signature v2 и zipalign verified; artifact registry source revision `c3f2957`.
- **Ограничение:** instrumentation emulator не завершил boot без KVM; GitHub Actions instrumentation и физическое устройство ещё не проверены.
- **Следующий шаг:** дождаться Android instrumentation CI, затем проверить устройство и убрать 13 новых SetTextI18n warnings.

### 2027-01-01 — резервные снимки и проверка DevAgent/Backend
- **Направление:** инфраструктура / DevAgent / Backend.
- **Изменения:** созданы и проверены три Git bundle для основного checkout, MHR integration mirror и локального DevAgent; сохранены untracked backup-файлы зеркала.
- **Проверки:** git bundle verify успешно для всех трёх bundle; основной Python suite 865 passed; Memory Gateway 34 passed; Speech Gateway 9 passed; DevAgent CTest 26/26 passed.
- **Резервирование:** создан daily backup draft Termalin с keep_last=7; фактическое расписание начнёт работать только после подтверждения владельцем.
- **Следующий шаг:** дождаться PR CI и подтвердить backup draft в Termalin cabinet.

### 2027-01-01 — серверные и проектные unit-тесты
- **Направление:** DevAgent / Backend / Memory / Speech / общий Python suite.
- **Ревизия:** чистый worktree GitHub main `ff4bd5a`; локальный DevAgent checkout `7e2f036`.
- **Проверки:** основной Python suite — 865 passed, 1 warning, 128 subtests; Memory Gateway — 34 passed, 1 warning; Speech Gateway — 9 passed, 1 warning; DevAgent CMake build — success, CTest — 26/26 passed.
- **Ограничения:** gateway unit tests используют mocks; PostgreSQL/Qdrant/Speech runtime не развёрнуты. Android Gradle и instrumentation на Termalin невозможны без JDK/Android SDK; CI PR #539 ожидает runner.
- **Следующий шаг:** дождаться CI PR #539 и подготовить runtime environment для gateway integration.

### 2027-01-01 — добавлена проектная документация передачи состояния
- **Направление:** документация / координация проекта.
- **Ветка / PR:** [docs/project-state-handoff-20270101 / PR #547](https://github.com/denisa141-wq/AutoMindAI/pull/547).
- **Изменения:** добавлены PROJECT_STATE_RU.md, TASKS_RU.md и CHANGELOG_RU.md с подтверждённым состоянием GitHub/Termalin, резервными снимками, CI и приоритетами.
- **Проверки:** проверено содержимое файлов через GitHub; документационный PR открыт, CI ожидает завершения.
- **Следующий шаг:** дождаться CI и review PR #547.

### 2027-01-01 — повторный аудит и стабилизация Android voice/avatar PR
- **Направление:** APK / Chat / Voice / Avatar / DevAgent / инфраструктура.
- **GitHub main:** `ff4bd5a3443d76258ffea607772d4c38f5b8461e`.
- **PR:** [#539](https://github.com/denisa141-wq/AutoMindAI/pull/539), ветка `fix/avatar-profile-lifecycle-and-docs-20270101`.
- **Текущий PR head:** `c3f2957593fc92ebb93232f77d35092bdd3d0b3b`.
- **Изменения:** в Android TTS error callback добавлено единое завершение аудио/аватарного хода с повторным запуском voice recognition; нормальный playback completion использует тот же helper. Обновлён устаревший static assertion, чтобы проверять общий `AvatarPresentationState` вместо удалённого прямого свойства portrait.
- **Коммиты PR:** `c5dfe7a`, `0aaf9ff`, `7dcdee0`, `c3f2957`.
- **Проверки:** `git diff --check` passed; Python syntax compile passed; ручной запуск всех функций `tests/test_android_avatar_presentation_contract.py` — 15/15 passed.
- **CI:** для нового PR head Android APK, instrumentation, AutoMindAI CI, avatar contract, Qt и MHR jobs были запущены/ожидали выполнения на момент фиксации записи. Итог не объявляется до завершения.
- **Сверка сервера:** основной checkout на 61 commit позади GitHub main и содержит 13 modified tracked files + 14 untracked entries. Созданы patch/archive snapshots; файлы не сбрасывались.
- **Ограничения:** Termalin host доступен, но в среде не обнаружены Java, Android SDK, Cargo, Docker и работающие AutoMindAI gateway/database services. Физическое Android-устройство не проверялось.
- **Следующий шаг:** дождаться обязательных CI PR #539; затем выполнить Android APK/runtime тесты и безопасно сверить локальные DevAgent изменения с GitHub main.

### 2027-01-01 — проверка основной ветки и DevAgent
- **Направление:** GitHub / DevAgent.
- **AutoMindAI main:** commit `ff4bd5a`; CI run 4767 success, Qt run 3185 success.
- **DevAgent main:** последний обнаруженный GitHub commit `009d58c030d7c174cbc8d7dab34b10d5bad65a20`; C++ CI run 545 success.
- **Риски:** локальный DevAgent checkout имеет 3 commit ahead от устаревшего origin/main; приватный remote fetch из Termalin не авторизован. Изменения не отправлялись и не объединялись.
- **Следующий шаг:** сравнить локальные DevAgent commits с текущей удалённой историей до переноса.

