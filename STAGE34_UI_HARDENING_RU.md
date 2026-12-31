# AutoMindAI 0.4.0 — Stage34 UI hardening and verification

**Дата:** 2026-12-31
**Статус:** локально подготовленный кандидат исходников; не production release и не APK.
**База:** `AutoMindAI-0.4.0-STAGE32-ANDROID-BUILD-GATE.zip`
**Stage32 SHA-256:** `913bc8190c410416bd2dec27b5de9d84a063630cca62aa148ea972ef902857e5`
**Stage33 input SHA-256:** `bba21b07119f18a8a486096393ab81abf07cc308c6295d965b71886d8c7315f9`

## Сводка

Stage34 продолжает Stage33, не создавая альтернативный GUI и не заменяя контроллеры. Сохранены существующая Qt Quick оболочка, страницы, навигация, контроллеры профиля и аватара, а также ранее добавленные Stage33 визуальные элементы.

## Изменения Stage34

1. Удалены скрытые (`visible: false`) кнопки/индикаторы верхней панели, которые продолжали вычислять привязки к мультимедийным контекстным объектам даже когда Qt Multimedia не собран и контроллеры равны `nullptr`. Действующие элементы управления в панели состояния оставлены; кнопка остановки TTS остаётся с null-safe условием доступности.
2. Введена единая регистронезависимая проверка состояния STT/TTS. Статусы вроде «Ошибка», «Микрофон не найден», «недоступен», «не настроен» и «не поддерживается» больше не отображаются как здоровое состояние.
3. Статус DevAgent показывает «Настроен», когда задана конфигурация, вместо недоказанного «Подключён». Реальное состояние выполнения задачи по-прежнему отображается отдельно.
4. Улучшено компактное размещение боковой панели и правой панели состояния при ширине окна менее 1280 px. Минимальный размер окна оставлен 1040×720 px; существующие пункты навигации и действия сохранены.
5. Для классического портрета подключён имеющийся `assistant_portrait_speaking.jpg` как четырёхкадровая анимация во время обработки/озвучивания. `AnimatedSprite` не использует несуществующее свойство `status`; частота снижается до 2 FPS в режиме экономии ресурсов. GIF-анимации также учитывают настройку снижения частоты.
6. Удалены вводящие в заблуждение жёсткие упоминания Ollama там, где отображается конфигурация общего локального AI-провайдера.
7. Добавлен отдельный набор из 7 статических регрессионных тестов `tools/tests/test_stage34_qml_ui_contract.py`.
8. Исправлен режим запуска `android/gradlew` на `0755`; содержимое wrapper не изменялось. Предыдущее состояние UI-файлов сохранено в `.local-backups/stage34-prechange/`.

## Проверки

| Проверка | Результат |
|---|---:|
| Python: `tests`, `tools/tests`, `tools/validation` (без `tests/blender`) | 724 PASS |
| Subtests | 116 PASS |
| Stage34 UI regression checks | 7/7 PASS |
| Qt/QML delimiter scan | PASS |
| FILE_MANIFEST update + `--check` | PASS |
| CMake Release configure | PASS |
| Полная Ninja build основного C++/DevAgent targets | PASS |
| CTest полный список | 129 PASS / 1 environment-blocked |
| CTest без Landlock-зависимого теста | 129/129 PASS |
| `android/gradlew` mode | `0755` |

### Landlock caveat

Единственный полный CTest-сбой — `automindai_restricted_process_executor_tests`: среда не позволяет применить Landlock, и исполнитель возвращает `SandboxUnavailable`, не запуская процесс. Это fail-closed поведение. Проверено отдельным harness: статус `SandboxUnavailable`, ошибка `Landlock could not be applied; execution was blocked`. Исходники DevAgent ради обхода ограничения не менялись. Для подтверждения allowlisted запуска требуется Linux host/container, где Landlock доступен.

## Не проверено / ограничения среды

- Qt 6.2+ Network SDK отсутствует; CMake отключил desktop Qt GUI target. Поэтому QML runtime load/render и Qt GUI unit tests не выполнялись. Синтаксические delimiters и проектные UI-контракты проверены статически, но это не заменяет Qt runtime validation.
- Android Gradle/APK build, Kotlin/JUnit tests, ARM64 NDK, JNI, GGUF inference и физическое Android-устройство не проверялись в этой работе.
- Визуальный UI screenshot test не выполнялся.
- Full Qt/Unreal hardware, Windows/macOS и production server deployment не выполнялись.

## Сохранение совместимости и границы изменений

- Не изменялись Android `MainActivity`, JNI, Qwen model integrity / download state, серверные шлюзы и протоколы.
- Не изменялись DevAgent/Core исходники и поведение; только общий CMake build и его тесты запускались как проверка.
- Не изменялись Unreal, MHR skeleton, anatomy, DNA/RigLogic и Skin Weights.
- Не выполнялись GitHub push/pull/PR/merge, серверная загрузка или production deployment.
- Исходные Stage32 и Stage33 архивы оставлены без изменений. Stage34 — отдельная рабочая копия и кандидат на дальнейшую интеграцию.

## Рекомендация перед слиянием

Проверить Qt/QML на машине с Qt 6.2+ Network SDK, выполнить Android Gradle unit/lint/build gates и установить APK на физическое устройство. DevAgent restricted process test следует повторить на Linux-среде с рабочим Landlock. До прохождения этих проверок Stage34 не считать merge-approved или release-ready.
