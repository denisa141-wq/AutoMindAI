# AutoMindAI Stage42 — защита жизненного цикла сборок и каталога приложений

**Статус:** candidate. Логика реестра, адаптеры CMake и Gradle, а также обновление представления Qt/QML подготовлены. Полноценные платформенные GUI/Android сборки в данной среде не подтверждены.

## База и сохранность

Stage42 создан поверх исходного дерева Stage41 `AutoMindAI-0.4.0-STAGE41-BUILD-REGISTRY-UI-INTEGRATION-CANDIDATE.zip` (SHA-256 Stage41: `52d0b35335131837a8bd8e02ff4886dafcc1ec665db9db0ba3c36e8c40302bc3`). Перед изменениями сделаны резервные копии семи затрагиваемых файлов Stage41. Изменения Stage42 ограничены CMake, Android Gradle, реестром, его тестами/документацией и отображением канала в Qt/QML. Android memory, голос, аватар, DevAgent и остальные модули не заменялись и не удалялись.

`android/gradlew` сохранён с режимом `0755`, восстановленным в Stage41. GitHub, сервер и Desktop Commander не использовались.

## Исправленные первопричины

1. **Гонка сборок.** Ранее медленная старая сборка могла завершиться после новой и перезаписать `current`. Теперь перед производством артефакта создаётся build ticket. В реестре хранится последний начатый ticket каждого канала. Только он может обновить указатель `current`; более старый, завершившийся позднее, сохраняется как `superseded` в истории.
2. **Gradle `UP-TO-DATE`.** Ранее финализатор мог повторно зарегистрировать старый файл из `build/outputs`. Теперь регистрация требует `TaskState.didWork` и действительный ticket. При `didWork=false` файл не пере-регистрируется.
3. **Смешивание APK и AAB.** Для Android заведены отдельные каналы `debug-apk`, `release-apk`, `release-aab`; Desktop использует `desktop`. Сборка Debug не заменяет Release APK или AAB.
4. **Сохранение Stage40/41 истории.** Реестр остаётся на schema version 1 и читает старые записи. При первом запуске нового канала текущий указатель старого формата автоматически переводится в подходящий канал по имени файла/платформе. Файлы и записи истории не удаляются.
5. **Идентичные байты, разные сборки.** ID записи включает build-ticket suffix. Поэтому byte-identical артефакты из разных поколений сохраняют отдельные build provenance, при этом файл payload дедуплицируется по SHA-256.
6. **Необязательность каталога для самой сборки.** CMake регистрация использует `--best-effort`: недоступность пользовательской папки каталога не ломает компиляцию Desktop. При этом невалидный/неполный пакет не публикуется.
7. **Qt/QML.** Карточки показывают канал рядом с платформой. Суперседированные успешные сборки остаются в истории и не изображаются как текущие. Существующий fallback для старого platform-only реестра сохранён.

## Поток сборки после Stage42

Перед `assembleDebug`, `assembleRelease` и `bundleRelease` Gradle запускает отдельную dependency-задачу, которая резервирует ticket для именно этого вызова. Это сделано до packaging task, чтобы ticket существовал даже для build-cache output. После задачи финализатор различает три случая: failure закрывает ticket как `failed`; `UP-TO-DATE`/skip без output закрывает его как `cancelled` и не регистрирует старый файл; фактическое выполнение или `FROM-CACHE` регистрирует найденный выход как `pending`. Отдельные задачи `verifyAndPublishDebugApkArtifact`, `verifyAndPublishReleaseApkArtifact` и `verifyAndPublishReleaseAabArtifact` резервируют новый verification ticket только после успешного завершения зависимостей package + unit tests + lint и публикуют конкретный APK/AAB как `passed`. Поэтому up-to-date выход можно явно перепроверить, не выдавая его за повторно собранный пакет.

CMake Desktop резервирует ticket на этапе `PRE_LINK`, сохраняет результат сборки как `pending` на `POST_BUILD`; цель `verifyAndPublishDesktopArtifact` создаёт отдельный verification ticket, выполняет CTest и только после нулевого результата публикует исполняемый файл как `passed`.

Предыдущий проверенный пакет остаётся текущим, пока новый не прошёл gate. После успешной проверки новый пакет становится текущим в своём канале, прежняя версия остаётся в истории.

## Проверки Stage42

- `python -m py_compile tools/artifact_registry.py tools/tests/test_artifact_registry.py` — PASS.
- `python -m pytest -q tools/tests` — **41 passed**.
- Тесты покрывают гонку старого/нового build ticket, успешную/неудачную публикацию, независимые каналы APK/AAB/Desktop, миграцию legacy current pointers, повреждённый реестр, небезопасные версии/каналы, атомарные конкурентные записи, несовпадение metadata ticket и best-effort ошибки каталога.
- CMake configure Stage42 с Ninja — PASS.
- `cmake --build ... --target automindai -j2` — PASS; `automindai --version` вернул `0.28.0`.
- Минимальный CMake lifecycle smoke-test повторно выполнен — PASS: `PRE_LINK` ticket, `POST_BUILD` pending и CTest success → `passed/current`.
- Негативный CMake smoke-test повторно выполнен — PASS: намеренно проваленный CTest не опубликовал новый кандидат и сохранил предыдущий проверенный `current`; проверено по registry JSON (`filename=previous-executable`).
- Kotlin standalone parser не обнаружил синтаксических ошибок Gradle Kotlin DSL; standalone `kotlinc` при этом сообщил ожидаемые unresolved references для Gradle/AGP DSL, поскольку classpath Gradle отсутствует. Это не эквивалент исполнения Gradle.
- `git diff --check` — без замечаний.
- Архив ZIP CRC и SHA-256 проверены после упаковки.

## Ограничения

- Qt 6.2+ GUI/Network SDK в среде отсутствует. C++ `ArtifactRegistryController` и QML экран включены в кандидат, но Qt GUI target не собран и QML runtime не запускался.
- Gradle 9.9.4 и Android SDK/NDK toolchain в среде недоступны. APK/AAB не собирались; Kotlin DSL исполнение через AGP не подтверждено.
- Полный CTest набор Stage42 не запускался: доступная CLI-цель собрана, но Qt targets отключены из-за отсутствия Qt SDK. Полный CTest stage38/41 baseline остаётся отдельной предыдущей проверкой, а не утверждением о выполнении на Stage42.
- `passed` отражает только автоматический gate, указанный адаптером. Он не заменяет установку и ручную проверку на физическом Android-устройстве или каждой Desktop ОС.

## Ключевые файлы

- `tools/artifact_registry.py` — build tickets, channel slots, legacy migration и атомарный registry.
- `android/app/build.gradle.kts` — реальная регистрация Gradle output, защита от `UP-TO-DATE`, отдельные verify/publish каналы.
- `CMakeLists.txt` — Desktop ticket, pending регистрация и CTest gate.
- `src/gui/artifact_registry_controller.cpp` — чтение per-channel current pointer и legacy fallback.
- `qml/Main.qml` — отображение канала и истории.
- `tools/tests/test_artifact_registry.py` — регрессионные тесты.
