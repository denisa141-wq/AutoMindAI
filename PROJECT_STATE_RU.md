# AutoMindAI — текущее состояние проекта

> Обновлено 2027-01-01 по фактической проверке GitHub и Termalin. Статусы не заменяют тесты на целевом Android-устройстве.

## Основная информация

- GitHub: https://github.com/denisa141-wq/AutoMindAI
- Текущий GitHub main: `c9ddc7a65b6f7d60dd529f7198ac0906c879c47c`.
- DevAgent: https://github.com/denisa141-wq/AutoMindAI-DevAgent
- Termalin host: `dsw-612782-c6746645-m66vg` (Ubuntu 22.04, Singapore, Full access).
- PR #539 был слит 2027-01-01 в 15:14 UTC; merge commit: `20fc3fa60a5c9878484359d864296c9c330cec41`. Слияние выполнил внешний участник/процесс, не эта сессия.
- Открытый PR #560: [Android voice lint cleanup](https://github.com/denisa141-wq/AutoMindAI/pull/560), head `95171f8167aa4a2b73872967a831158ecd8d4ed8`.
- PR #560 candidate APK: 34,798,651 bytes, SHA-256 `e15f99a58c152245430a88bd8981b15f97ecc319e498b63aefaa60c2b9e4a69f`; artifact registry validation passed for exact PR head.
- Открытый PR #547: [project state handoff docs](https://github.com/denisa141-wq/AutoMindAI/pull/547).
- Автомобильная диагностика исключена из текущего плана.

## Android — проверенный результат

- После PR #539 на чистом main выполнены `:app:testDebugUnitTest`, `:app:assembleDebug` и `:app:assembleDebugAndroidTest`.
- Android unit tests: 198 passed, 0 failures.
- `verifyAndPublishDebugApkArtifact`: BUILD SUCCESSFUL.
- APK 0.4.0: 34,790,798 bytes; SHA-256 `17f48d18ba1534bbddab665649ffce17183b759ef4715523092bc4d4050be738`.
- APK Signature v2 и zipalign проверены. Instrumentation APK собран, но connected instrumentation на устройстве не выполнен.
- Lint main после PR #539: 0 errors, 159 warnings. До PR было 145 warnings; добавились предупреждения hardcoded voice UI strings и backup-rule warning.
- В PR #560 добавлены Android string resources, явные legacy backup exclusions и обновлены stale contract tests. На его рабочей копии: Android unit tests 198 passed; root Python suite 876 passed; lint 0 errors, 141 warnings. PR ещё не слит.
- Текущий main root Python suite после PR #539: 874 passed, 2 failed, 1 warning, 128 subtests. Обе ошибки — устаревшие source-contract assertions; PR #560 их исправляет.

## GitHub CI

- Main после PR #539: Android APK, instrumentation, AutoMindAI CI, avatar contract, Qt и MHR jobs были в очереди на момент последней проверки.
- PR #560: AutoMindAI CI, Android APK, instrumentation, avatar contract, Qt и MHR checks ожидают runner.
- Не объявлять CI успешным до получения завершённых runs с conclusion=success.
- Не сливать PR #560 до успешных обязательных checks.

## DevAgent

- GitHub main: последний обнаруженный commit `009d58c030d7c174cbc8d7dab34b10d5bad65a20`; C++ CI run 545 — success.
- Локальный Termalin checkout: HEAD `7e2f036`, 3 commit ahead от сохранённого `origin/main` `faebcac`.
- GitHub main уже содержит более новые аналогичные исправления idempotency и test isolation. Приватный git fetch из Termalin не авторизован; локальные commits не отправлялись и не перезаписывались.
- Локальная CMake build прошла, CTest 26/26 passed.
- Не переносить локальные commits целиком без проверки diff против текущего GitHub main.

## Gateway и backend

- Memory Gateway unit suite: 34 passed, 1 warning.
- Speech Gateway unit suite: 9 passed, 1 warning.
- Эти тесты используют mock/runtime fakes и не подтверждают live deployment.
- На текущем Termalin host не обнаружены работающие процессы/systemd units AutoMindAI, DevAgent, Speech Gateway, Memory Gateway, PostgreSQL или Qdrant.
- Docker отсутствует. Реальные PostgreSQL/Qdrant/Speech services не подтверждены.
- API, WebSocket, TLS и production auth требуют отдельной live проверки.

## Termalin и сохранность данных

### Основной рабочий каталог

Путь: `/home/admin/workspace/AutoMindAI-projects/AutoMindAI`

- Локальный HEAD: `8946dc53`.
- Ветка main отстаёт от origin/main на 61 commit.
- Сохранено 13 изменённых tracked-файлов и 14 untracked entries.
- Незакоммиченные изменения не сбрасывались и не переносились автоматически.
- Snapshot patch/archive:
  - `AutoMindAI-main-8946dc5-working-tree-20270101T145500Z.patch`
  - `AutoMindAI-main-8946dc5-index-20270101T145500Z.patch`
  - `AutoMindAI-main-8946dc5-untracked-20270101T145500Z.tar.gz`
- SHA-256 working-tree patch: `c2559c52c077c126d4580e303eec2559303d670ab3ac5fb3b96c204f1c88de63`.
- SHA-256 untracked archive: `cc6b622d648bf057128ca3e3aca296517b7d21f8330e0ccfacf2d926edc3a864`.

### Локальное зеркало AutoMindAI

Путь: `/home/admin/workspace/AutoMindAI`

- Ветка `integration/android-mhr3d-bevy-on-main-20270101`.
- На момент аудита: 3 commit ahead / 33 behind относительно origin/main.
- 17 untracked backup-файлов сохранены отдельным архивом.

### Git bundles

Три bundle созданы и проверены через `git bundle verify`:
- `AutoMindAI-canonical-main-8946dc53.bundle` — SHA-256 `c6b269a646b6a6bdf4c7780037c776a7bf7bafb9b341f84665a87fedce6e1f27`.
- `AutoMindAI-mhr3d-integration-31b3fcc.bundle` — SHA-256 `40b8f0032f1cbee24523f9ab207e809b905b9e7454329549fd7a2ef2b6f48ffb`.
- `AutoMindAI-DevAgent-local-main-7e2f036.bundle` — SHA-256 `1bda48efaf497a02c11f299fa74ba7e303a72cbe356ac04a453a86a28425d53b`.

### Build environment

- JDK 17 установлен в `/usr/lib/jvm/java-17-openjdk-amd64`.
- Android SDK 37, NDK 27.2.12479018 и CMake 3.22.1 установлены в `/opt/android-sdk`.
- Cargo и Docker отсутствуют.
- Хост не поддерживает KVM/VMX/SVM. Программный TCG emulator не завершил boot; connected instrumentation локально не подтверждён.
- Физическое Android-устройство не подключено.

### Автоматические backups

- Snapshot и Git bundles созданы вручную.
- Создан daily Termalin backup draft, keep_last=7. Он не активен до подтверждения владельцем: [подтвердить backup job](https://termal.in/account#backup-draft=03a0c2db-3216-4c5b-81cc-871ed1cae924).

## Последние выполненные задачи

1. Повторно проверены GitHub и Termalin; сохранены незакоммиченные изменения и локальные ветки.
2. Исправлен TTS error recovery в PR #539; PR слит внешним участником.
3. Main Android build и 198 unit tests подтверждены локально; APK и instrumentation APK собраны.
4. Обнаружены 2 stale Python contract tests и lint regression после PR #539.
5. В PR #560 исправлены эти тесты, 13 voice UI string warnings и backup-rule warning; root Python suite 876 passed, lint 141 warnings.
6. DevAgent build/CTest 26/26, Memory Gateway 34/34 и Speech Gateway 9/9 прошли.

## Правила продолжения

- Не очищать основной серверный checkout; не выполнять reset/stash на его рабочем дереве.
- Создавать чистые worktree от актуального origin/main.
- Переносить старые изменения только после проверки происхождения и diff.
- Не выполнять force push.
- Не считать APK, голос или backend полностью работающими без runtime evidence.
- PR #560 сливать только после зелёных обязательных checks.
