# AutoMindAI — текущее состояние проекта

> Обновлено 2027-01-01 по фактической проверке GitHub и Termalin. Статусы ниже не заменяют проверки на целевом Android-устройстве.

## Основная информация

- GitHub: https://github.com/denisa141-wq/AutoMindAI
- Основная ветка: `main`
- Подтверждённый HEAD main: `ff4bd5a3443d76258ffea607772d4c38f5b8461e`
- DevAgent: https://github.com/denisa141-wq/AutoMindAI-DevAgent
- Termalin host: `dsw-612782-c6746645-m66vg` (Ubuntu 22.04, Singapore, Full access)
- Открытый интеграционный PR: [#539](https://github.com/denisa141-wq/AutoMindAI/pull/539)
- Открытый PR проектной документации: [#547](https://github.com/denisa141-wq/AutoMindAI/pull/547)
- PR #539 head после текущих исправлений: `c3f2957593fc92ebb93232f77d35092bdd3d0b3b`
- Автомобильная диагностика в текущий план разработки не входит.

## Подтверждённые результаты

- Основной AutoMindAI CI для main: run 4767 — success.
- Qt build для main: run 3185 — success.
- DevAgent C++ CI: run 545 — success.
- PR #539 открыт, mergeable=true; на текущем head c3f2957 Android APK, instrumentation, AutoMindAI CI, avatar contract, Qt и MHR jobs стоят в очереди. Не сливать до успешного обязательного CI.
- В PR #539 исправлен сценарий завершения голосового хода при ошибке Android TTS: сбрасывается состояние речи/аватара и возобновляется прослушивание. Исправлена устаревшая проверка контракта 2D/3D аватара.
- Локальная ручная проверка всех функций файла `tests/test_android_avatar_presentation_contract.py`: 15/15 passed. Python syntax и `git diff --check` passed.
- Основной Python suite на чистом worktree main: 865 passed, 1 warning, 128 subtests passed.
- Memory Gateway unit suite: 34 passed, 1 warning. Speech Gateway unit suite: 9 passed, 1 warning.
- DevAgent local CMake build: success; CTest: 26/26 passed.
- Android Gradle: `:app:testDebugUnitTest` и `:app:assembleDebug` прошли; 193 Kotlin/JVM unit tests passed.
- `verifyAndPublishDebugApkArtifact` прошёл. APK 0.4.0, 34,790,734 bytes, SHA-256 `58f7503610e75290bb51762fdbad467e6dcd60f367c2e4f7fc38badaeb149ac4`; signature v2 и zipalign проверены. Artifact registry current source revision — PR #539 head `c3f2957`.
- Android lint: 0 errors, 158 warnings; main baseline — 145. 13 дополнительных SetTextI18n warnings связаны с русскими строками новых voice UI; отдельно запланировать локализацию/cleanup.
- Локальная instrumentation попытка заблокирована средой: CPU/host не поддерживает KVM (нет vmx/svm); TCG emulator не завершил boot и Gradle увидел Unknown API Level. GitHub Actions instrumentation остаётся обязательной проверкой.
- Эти unit/static проверки не заменяют Android Gradle build, instrumentation, живой backend с PostgreSQL/Qdrant и тест на физическом устройстве.

## Сверка Termalin и GitHub

### Основной рабочий каталог

Путь: `/home/admin/workspace/AutoMindAI-projects/AutoMindAI`

- Локальный HEAD: `8946dc53`.
- Ветка `main` отстаёт от `origin/main` на 61 commit.
- Сохранено 13 изменённых tracked-файлов и 14 untracked entries.
- Незакоммиченные Android-изменения не сбрасывались и не переносились автоматически.
- Резервные снимки находятся вне репозитория в `/home/admin/workspace/recovery-snapshots/`:
  - `AutoMindAI-main-8946dc5-working-tree-20270101T145500Z.patch`
  - `AutoMindAI-main-8946dc5-index-20270101T145500Z.patch`
  - `AutoMindAI-main-8946dc5-untracked-20270101T145500Z.tar.gz`
- SHA-256 working-tree patch: `c2559c52c077c126d4580e303eec2559303d670ab3ac5fb3b96c204f1c88de63`.
- SHA-256 untracked archive: `cc6b622d648bf057128ca3e3aca296517b7d21f8330e0ccfacf2d926edc3a864`.
- Созданы и проверены три Git bundle:
  - `AutoMindAI-canonical-main-8946dc53.bundle` — SHA-256 `c6b269a646b6a6bdf4c7780037c776a7bf7bafb9b341f84665a87fedce6e1f27`.
  - `AutoMindAI-mhr3d-integration-31b3fcc.bundle` — SHA-256 `40b8f0032f1cbee24523f9ab207e809b905b9e7454329549fd7a2ef2b6f48ffb`.
  - `AutoMindAI-DevAgent-local-main-7e2f036.bundle` — SHA-256 `1bda48efaf497a02c11f299fa74ba7e303a72cbe356ac04a453a86a28425d53b`.
- Untracked backup-файлы зеркала дополнительно сохранены в `AutoMindAI-mirror-untracked-backups-20270101.tar.gz`.
- Общий размер recovery snapshots: около 182 MB.
- Создан проект резервного копирования Termalin (daily, keep 7) как draft. Он не активен до подтверждения владельцем: [подтвердить backup job](https://termal.in/account#backup-draft=03a0c2db-3216-4c5b-81cc-871ed1cae924).

### Локальное зеркало AutoMindAI

Путь: `/home/admin/workspace/AutoMindAI`

- Ветка `integration/android-mhr3d-bevy-on-main-20270101`.
- На момент проверки: 3 commit ahead / 33 behind относительно origin/main.
- 17 untracked backup-файлов.
- Ветка не объединялась: сначала требуется отдельное сравнение с актуальным main и проверка крупных бинарных ресурсов.

### DevAgent

Путь: `/home/admin/workspace/AutoMindAI-projects/AutoMindAI-DevAgent`

- Локальный HEAD: `7e2f036`, локальная ветка на 3 commit впереди сохранённого `origin/main` `faebcac`.
- GitHub main содержит более позднюю историю; последний обнаруженный commit: `009d58c030d7c174cbc8d7dab34b10d5bad65a20`.
- C++ CI для этого GitHub commit: run 545 — success.
- Обновление приватного Git remote из Termalin не прошло из-за отсутствия GitHub-авторизации. Локальные 3 commit не отправлялись и не перезаписывались. Перед синхронизацией требуется сравнить их с текущим GitHub main.

## Инфраструктурные ограничения

- Termalin доступен. JDK 17 установлен в `/usr/lib/jvm/java-17-openjdk-amd64`, Android SDK 37/NDK 27.2/CMake 3.22.1 — в `/opt/android-sdk`.
- Cargo и Docker отсутствуют. На хосте нет KVM/VMX/SVM; Android emulator TCG не смог завершить boot, поэтому connected instrumentation локально не подтверждён.
- Не обнаружены процессы и systemd units с именами AutoMindAI, DevAgent, Speech Gateway, Memory Gateway, PostgreSQL или Qdrant.
- Наличие слушающих портов само по себе не подтверждает работу сервисов AutoMindAI.
- Поэтому серверные Speech/Memory Gateway, базы, модели и production API пока не считаются запущенными или проверенными.
- Серверный каталог и незакоммиченные файлы сохраняются до отдельного безопасного переноса.

## Статус направлений

| Направление | Статус | Подтверждение | Следующий шаг |
|---|---|---|---|
| Android APK | APK собран и проверен; runtime на устройстве не подтверждён | 193 unit tests; verifyAndPublish success; SHA-256 и signature v2 verified; lint 0 errors | Дождаться GitHub instrumentation и проверить физическое устройство |
| AI Chat | Реализация есть, runtime не подтверждён | Android ChatController, local GGUF и provider fallback в коде | Проверить Android unit tests и реальный запрос на устройстве |
| Voice | На проверке | SpeechRecognizer, Faster-Whisper capture, Qwen3 TTS gateway и Android TTS fallback в коде | Проверить полный audio E2E и отказоустойчивость |
| 2D/3D Avatar | На проверке | 2D portrait, Filament MHR и экспериментальный Bevy preview | Проверить Android GPU/GLB и физическое устройство |
| DevAgent | CI успешен, серверная синхронизация заблокирована | GitHub C++ CI run 545 | Сверить локальные 3 commit с GitHub main |
| Memory Gateway | Unit tests пройдены, runtime не подтверждён | 34/34 passed; PostgreSQL/Qdrant не запущены/не проверены | Проверить развёртывание, auth, outbox и retrieval |
| Backend/API | Не подтверждён runtime | Исходники gateway и протоколов есть | Подготовить среду и выполнить health/auth tests |

## Последняя выполненная работа

- Проведён повторный аудит GitHub и Termalin.
- Сохранены незакоммиченные изменения основного серверного checkout.
- В PR #539 добавлено восстановление голосового диалога после ошибки TTS.
- Обновлён устаревший static contract test для общего AvatarPresentationState.
- Ручная проверка: 15/15 contract tests passed; Python syntax и diff hygiene passed.
- Изменения находятся в PR #539, в main не слиты.

## Правила продолжения

1. Не очищать основной серверный checkout и не применять к нему reset/stash.
2. Создавать чистые worktree от актуального origin/main.
3. Переносить изменения из старых worktree только после проверки diff и происхождения.
4. DevAgent не синхронизировать force push; сначала сравнить расхождение.
5. Не заявлять о работающем APK, аудио или backend без соответствующего runtime evidence.
6. Сливать PR только после обязательных успешных проверок.
