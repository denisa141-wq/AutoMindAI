# AutoMindAI Android 0.4.0 — Stage32: исправление Android build gate

Дата: 30 декабря 2026 года.
Статус: **исправления конфигурации внесены; исходный кандидат готов к следующему Android CI-прогону, но APK не собран в текущей среде**.

## Обнаруженные причины риска

1. Android API 37 публикуется SDK Manager как `platforms;android-37.0`. Простое `compileSdk = 37` не задаёт minor API level явно и может заставить AGP искать несовпадающий SDK path `android-37`.
2. Android CI workflows не везде явно устанавливали закреплённые версии NDK и CMake, хотя Android Gradle конфигурация требует NDK `27.2.12479018` и CMake `3.22.1`.
3. После извлечения предыдущего ZIP файл `android/gradlew` оказался без Unix execute bit. Исправлено на mode `0755`.

## Изменения Stage32

- `android/app/build.gradle.kts`: заменён краткий `compileSdk = 37` на явный DSL `compileSdk { version = release(37) { minorApiLevel = 0 } }`.
- `.github/workflows/android-apk.yml`: установка API 37.0, Build Tools 37.0.0, NDK 27.2.12479018, CMake 3.22.1 и platform-tools.
- `.github/workflows/android-instrumentation.yml`: добавлена установка тех же закреплённых NDK/CMake версий; API 37.0 и Android 35 emulator image сохранены.
- `.github/workflows/ci.yml`: уже содержал согласованные SDK/NDK/CMake версии; оставлен без изменений.
- `docs/ANDROID_COMPATIBILITY.md`: задокументировано соответствие API 37.0 и minorApiLevel.
- `tests/test_android_build_contract.py`: добавлены четыре регрессионные проверки согласованности compileSdk, API package, NDK/CMake и права запуска wrapper.
- Созданы резервные копии затронутых конфигурационных файлов в `.local-backups/stage32-android-sdk/`.

## Проверки

- Основной Python-набор проекта, training_engine и tools (Blender-only исключены): 742 passed; 116 subtests.
- Stage28/Stage29 memory-sync и guarded integration helpers: 34 passed.
- Experimental Python memory adapter: 35 passed, 2 skipped (нужны live-сервисы).
- llama.cpp gguf-py: 5 passed.
- Speech Gateway + Memory Gateway: 43 passed.
- Итого без двойного подсчёта: **859 passed, 2 skipped**, плюс 116 subtests.
- Новые Android build-contract tests включены в основной набор: 4/4 PASS.
- Python compileall: PASS.
- Изменённые GitHub Actions YAML workflows: синтаксически разобраны локальным YAML parser.
- `sh -n android/gradlew`: PASS; wrapper mode `0755`.
- Предыдущий Stage31 C++ Release build: все доступные non-Qt цели собраны; CTest 104/104 PASS.

## Что не удалось выполнить

- `./android/gradlew --version --no-daemon` запущен после восстановления execute bit, но wrapper не смог скачать Gradle 9.9.4: `UnknownHostException: services.gradle.org`.
- В контейнере отсутствуют Android SDK/NDK и локальный Gradle distribution. Поэтому Android unit tests, APK assemble, NDK build, emulator instrumentation и device tests не запускались.
- Qt 6 отсутствует; desktop GUI/QML и Windows CI не проверены локально.
- Live PostgreSQL/Qdrant и end-to-end модельный inference не проверялись.

## Интеграционные ограничения

- Архив не содержит `.git` metadata. Актуальный target branch и изменения других агентов нельзя проверить по этому архиву.
- GitHub не изменялся: нет push, PR update, merge или release.
- Сервер и DevAgent не изменялись; Desktop Commander не использовался.
- Перед merge требуется применить Stage30 overlay на точный checkout PR #513, сравнить изменения, прогнать Android CI и только после зелёных проверок интегрировать в main.

## Отдельный patch для точечной интеграции

- `patches/AutoMindAI-Stage32-Android-Build-Gate.patch`
- SHA-256: `f0503554d8b3b59efbb7e8a85cb7e8432a864e9121b8f9e992cab4147efedead`
- `git apply --stat`: 5 файлов, 61 insertion, 4 deletion.
- `git apply --check` и фактическое применение проверены на минимальном синтетическом дереве с сохранёнными pre-Stage32 версиями; после применения файлы совпали побайтно с кандидатом.
- Это не заменяет проверку применения на точном актуальном Git checkout PR #513.
