# AutoMindAI — Qwen4 и аудит параллельной работы (31.12.2026)

## Резервирование и исходная точка

- Исходная проверенная main на момент Qwen4-аудита: `27ab6cb690fca34d3dd2e922a64253ef9ca2351f`.
- Git bundle до Qwen4-профиля и исправлений main: `/home/admin/workspace/.automindai-safety/main-before-qwen4-provider-20261231.bundle`.
- SHA-256: `5f49c24d38f1cf8abe6ec18c47c1864197839b71c7c21a693d7a6658bde0994c`.
- Git bundle standalone DevAgent до полного аудита параллельных фикстур: `/home/admin/workspace/.automindai-safety/devagent-main-before-concurrency-audit-20261231.bundle`.
- SHA-256: `77a45e6bc4d8c6c09dc45b18f5cf3277ddbc0cdb4866e87372a5a91d519486c8`.
- GitHub network operations и Desktop Commander не использовались.
- Незатронутый `.nfs00000000046751e200000003` не добавлялся в Git и не удалялся.

## Выбор моделей

- **Основная облачная модель:** `qwen4-max` через Alibaba Cloud Model Studio. Регион Singapore (`ap-southeast-1`), workspace-specific base URL: `https://{WorkspaceId}.ap-southeast-1.maas.aliyuncs.com/compatible-mode/v1`.
- **Открытая self-hosted альтернатива:** `qwen4-35b-a3b`. Официальная GGUF-конверсия требует llama.cpp с `qwen4_moe`; опубликованные квантизации имеют крупные размеры (около 27.9 GB Q2_K, 32.9 GB Q4_K_M и 49 GB Q8_0).
- **Android offline:** закреплённая Qwen3 0.6B Q8_0 остаётся локальной моделью устройства, с прежней проверкой полного SHA-256. Qwen4 не помещается в APK и не заменяет автономную Android-модель.
- **Речь:** Qwen3-TTS остаётся самостоятельным TTS backend, а не частью LLM-модели.

## Изменения интеграции Qwen4

- Добавлен профиль `Qwen4ProviderProfile` с `qwen4-max` по умолчанию и `qwen4-35b-a3b` как альтернативой.
- Добавлен строгий валидатор OpenAI-compatible endpoints: HTTPS для cloud, только точный loopback HTTP для локального сервера, отбрасывание userinfo/query/fragment и незаполненного Workspace ID.
- Android UI получает Workspace ID, формирует Singapore endpoint, сохраняет URL/model как настройки, а API key — в Android Keystore.
- Для существующих установок с уже сохранённым API key сохраняется прежний cloud endpoint/model; для новых установок выбран Qwen4-Max. Настройки Qwen3 local endpoint/model сохраняются отдельно.
- Android Chat Completions добавляет системную роль, понимает текстовые content parts; `tool_calls` не исполняются молча — отображается явное сообщение о пока не подключённом цикле инструментов.
- Desktop `OpenAICompatibleProvider` поддерживает строковый и typed text-array `message.content`; `config/default.ini` задаёт Qwen4-Max для новых установок, cloud fallback остаётся выключенным до явного включения. Существующие user INI не перезаписываются.
- DevAgent task runtime пока не содержит собственного permissioned LLM Gateway. Он остаётся контролируемым планировщиком/исполнителем; прямые вызовы Qwen4 из DevAgent ещё не подключены. Нельзя считать эту часть завершённой только из-за поддержки общего Chat Completions протокола Android/Qt.

## Границы совместимости

Текущая интеграция использует non-streaming OpenAI Chat Completions. Текстовый prompt и текстовые ответы совместимы между Android и Qt/Desktop. Передача image/video, Responses API conversation state, streaming, function calling/tool loop, model-managed web search и отдельная интеграция Qwen4 в permissioned DevAgent Gateway остаются отдельными задачами. Qwen4-Max поддерживает эти возможности на стороне сервиса, но приложения AutoMindAI ещё не реализуют все соответствующие клиентские протоколы.

## Устранение гонок параллельных тестов

### Основной AutoMindAI

- Обнаружено и заменено 49 фиксированных temp path expressions в 36 C++ тестовых файлах, включая SQLite/ONNX/backup/scheduler/sync fixtures.
- Добавлен `tests/test_temp_directory.hpp`: PID + steady-clock ticks + atomic sequence; сохранение файлового extension.
- В C++ тестах больше нет фиксированных `std::filesystem::temp_directory_path() / "shared-name"` выражений.
- Перед embedded DevAgent sync standalone test files были сверены: CMakeLists, src и основные runtime-файлы побайтно совпадали.

### DevAgent standalone и embedded

- Найдено 83 фиксированных временных пути в 17 тестовых файлах standalone DevAgent; они заменены тем же генератором уникальных путей.
- Обновлены 18 файлов (17 tests + helper) в embedded `AutoMindAI/devagent/tests`; все test files теперь побайтно совпадают со standalone DevAgent.
- Исправление первичной гонки: процесс с одним и тем же `/tmp/automindai-developer-agent-test` мог удалить SQLite journal другого процесса.
- Отдельный DevAgent local main: `8b3c0ef` и `7e2f036`.

## Подтверждённые проверки

- Python: **846 passed**, **116 subtests passed**. После слияния ветки `2e74dcb4` повторный прогон завершился без предупреждений.
- Основной AutoMindAI C++/Qt Release: **117/117 CTest** после Qwen4-Max model ID, исправления provider response parser, синхронизации embedded DevAgent tests и Qt user-settings isolation.
- Два одновременно запущенных полных CTest набора основного AutoMindAI прошли по **117/117** каждый.
- Standalone DevAgent Release: все 70 Ninja build steps прошли; **26/26 CTest**. Два одновременных полных CTest запуска прошли по **26/26** каждый.
- Embedded DevAgent Release: все 70 build steps прошли; **26/26 CTest**. После синхронизации всех 18 test files с standalone DevAgent два одновременных CTest запуска прошли по **26/26** каждый.
- `FILE_MANIFEST.txt`: `python3 tools/update_file_manifest.py --check` — актуален. `git diff --check` пройден до коммитов.
- Qt user-settings isolation (`f54797f0`) включена в историю main: backup/profile/artifact registry overrides хранятся отдельно в `QStandardPaths::AppConfigLocation`; packaged `config/default.ini` остаётся источником defaults и не перезаписывается пользовательскими настройками. `backup_controller_qt_tests` и `profile_controller_qt_test` прошли в общем наборе 117/117.
- Mirror cleanup (`2e74dcb4`) включена в main через merge `112f1807`: streamed TemporaryFile закрывается контекстным менеджером; duplicate ZIP warning проверяется явно.
- Android Qwen4 Kotlin unit tests/APK ещё не прошли Gradle gate. Gradle 9.9.4 скачан; предыдущий Gradle вызов показал, что `ANDROID_HOME` не был передан в его окружение. Закреплённые API 37.0 / Build Tools 37.0 / NDK 27.2 переустанавливаются отдельным SDK Manager процессом; до его завершения не запускается второй SDK Manager в `/opt/android-sdk`.
- Реальный запрос Qwen4 не выполнялся: необходим пользовательский Workspace ID и API key Singapore. Секреты в репозитории и тестовых данных не создавались.
- Физическая установка APK и проверка на реальном Android-устройстве не выполнены.

## Слияния параллельных агентов

- `integration/qt-user-settings-isolation-20270101` (`f54797f0`) включена в `main` как родитель Qwen4-коммита `e2dc4cde`. Её изменения per-user Qt settings сохранены.
- `local-mirror/main` с коммитом `2e74dcb4` объединена локально в `main` коммитом `112f1807`. Сохранены изменения Termux inspector temporary-file cleanup и ZIP duplicate warning assertion.
- Root mirror `/home/admin/workspace/AutoMindAI` локально fast-forward до `112f1807`; commit и tree совпадают с основной рабочей копией. GitHub remote не использовался.


---

## Addendum — 2027-01-01 handoff reconciliation

This addendum supersedes only the earlier Android gate status above; the earlier numbers remain as historical results from their original run.

### Latest GitHub main and CI
- GitHub main at this addendum: 4122f5c1414f9a41fd5fb6cecb4d0a9e2a28cbb0; parent: 7d8294eccc20503bd6f37136ac256a9270e51c01.
- GitHub Actions AutoMindAI CI run 4599 for this main completed successfully. Linux ASan+UBSan, Windows MSVC x64, Windows Win32 core, PostgreSQL 16/libpq integration, Linux CMake Debug/tests and Android debug build/upload all concluded success.
- Separate Qt 6.12.1 workflow run 3057: Linux configure/build/tests succeeded; Windows build succeeded but CTest had 2 failures out of 120: profile_controller_qt_test (canonical registry path expectation) and backup_controller_qt_tests (exit 0xc0000409). Windows Qt is not fully green until those are diagnosed.

### Android Gradle gate in a separate Termalin workspace
- At local workspace commit 8946dc53, :app:verifyAndPublishDebugApkArtifact completed BUILD SUCCESSFUL with 61 tasks executed.
- Android unit tests: 155 tests, 0 failures, 0 errors, 0 skipped.
- Lint: 101 warnings, 0 errors.
- APK: 12,885,810 bytes, SHA-256 16bfc85cffeacfdbfb1310fd746e9ebf79a9da25dfa4956f4fb02159eb1dc6d7; apksigner verified APK Signature Scheme v2; check_apk.py passed. Included arm64-v8a/x86_64 llama JNI and 2D/GIF resources.
- This is a separate, smaller workspace APK and is not the canonical 117,922,827-byte Bevy/MHR artifact listed in docs/FINAL_LOCAL_MAIN_MERGE_2027-01-01_RU.md. Do not replace the latter with the former without comparing complete source ancestry/tree and artifact intent.
- The Termalin project server was offline at handoff; the local workspace at 8946dc53 also had uncommitted Android lint cleanup files. Its complete tree/ancestry could not be rechecked against this GitHub main. Reconnect Termalin before any attempt to merge or push those uncommitted changes.

### Android SDK and Gradle memory
- Pinned build components were restored and verified: API 37.0, Build Tools 37.0.0, NDK 27.2.12479018, CMake 3.22.1, Platform Tools 37.0.3 and Emulator 37.3.10.
- Extra side-by-side installation (API 37.2, NDK 30.0.16248370, CMake 4.4.5, Command-line Tools 24 and Google APIs x86_64 image) was started but not confirmed complete.
- Gradle Metaspace OOM was traced to the former 256 MiB cap. GitHub main already contains the 1 GiB heap / 768 MiB Metaspace / one-worker / non-parallel profile.

### Clarification of offline Android and Qwen4
- Qwen3 0.6B Android pin remains 639,446,688 bytes and SHA-256 9465e63a22add5354d9bb4b99e90117043c7124007664907259bd16d043bb031.
- Qwen4-Max is the cloud/server profile. The Android/Qt implementation still uses text-only non-streaming Chat Completions; image/video, streaming and tool-call execution are not yet client-integrated.
- No real Qwen4 credential or Workspace ID was used or committed.
