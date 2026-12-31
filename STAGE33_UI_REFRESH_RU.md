# AutoMindAI 0.4.0 — Stage 33: обновление меню и интерфейса

Дата: 2026-12-31
База: `AutoMindAI-0.4.0-STAGE32-ANDROID-BUILD-GATE.zip`
SHA-256 входного архива: `913bc8190c410416bd2dec27b5de9d84a063630cca62aa148ea972ef902857e5`

## Цель

Обновить существующую Qt/QML-оболочку AutoMindAI в направлении предоставленного макета: тёмная автомобильная рабочая станция, синие акценты, левая навигация, центральная область ассистента, правая панель состояния, нижний текстовый/голосовой ввод и быстрый выбор эмоций.

## Что изменено

- Обновлены основные размеры рабочего окна, отступы, ширина навигации и палитра Qt Quick.
- В верхней панели добавлены компактные индикаторы локального ИИ и доступности облачного резервного провайдера. Значения привязаны к существующим свойствам контроллера; фиктивные CPU/GPU/RAM-цифры не добавлялись.
- Центральный экран ассистента расширен; сохранены существующие 3D Loader, face/blend-shape bindings и резервный 2D-показ.
- Добавлен предоставленный пользователем GIF `assets/assistant_portrait_tech.gif` в Qt resource bundle. Классический портрет оставлен без замены.
- Уточнена документация контракта профиля: список `voice_style` приведён к значениям, которые реально поддерживает контроллер и показывает UI.
- В `ProfileController` добавлена отдельная настройка `assistant.avatar_portrait` (`classic` / `cyber`) с загрузкой, валидацией, сохранением и сбросом. Она относится только к UI-портрету и не меняет личность ИИ, голос, память, 3D-модель, скелет или веса.
- Названия режимов внешности приведены в соответствие с фактическим поведением: реалистичный 3D, стилизованный 3D, 2D-портрет и минималистичный режим.
- На главном экране добавлены быстрые эмоции, ввод запроса, кнопка микрофона и индикатор уровня звука, использующий реальные `inputLevel` и `listening` Speech Recognition Controller.
- Правая панель показывает состояния локального ИИ, DevAgent, распознавания речи, TTS и облачного резерва. Возвращены доступные кнопки теста и остановки TTS.
- Карточки главного экрана, имеющие соответствующий существующий раздел, получили переходы к нему. Не добавлялись фиктивные страницы для функций, у которых пока нет экранов/контроллеров.
- Qt-цветовые токены синхронизированы с Android `colors.xml`; существующий тест межплатформенной цветовой совместимости проходит.
- Восстановлен executable bit `0755` для `android/gradlew`. Исходный файл с режимом `0644` сохранён в резервной копии.

## Сохранность и конфликты

- Перед правками сохранены исходные версии затронутых файлов в `.local-backups/stage33-ui-prechange/`.
- `qml/Main.qml`, `qml/AutoMindTheme.qml`, `qml/Avatar3D.qml`, `src/gui/profile_controller.*`, `tests/profile_controller_qt_test.cpp` и `docs/ASSISTANT_PROFILE.md` сравнивались между Stage32, `AutoMindAI-main (5).zip` и `AutoMindAI-Unified-Core-DevAgent-Hardened-2026-12-30.zip`. До Stage33 эти файлы совпадали в трёх снимках.
- Найдено отдельное расхождение в корневых `CMakeLists.txt` и `config/default.ini` между Stage32/Main и Hardened-Core. Hardened-Core добавляет единый in-process DevAgent runtime, но его CMake ссылается на `src/modules/devagent_module.cpp`, `tests/devagent_module_integration_tests.cpp`, `tests/plugins/devagent_dependent_test_plugin.cpp` и `tests/config_invalid_devagent_runtime.ini`, которых нет в Stage32. Переносить только CMake/config без этих зависимостей небезопасно. Поскольку эта задача касается UI, а DevAgent защищён от изменений, этот runtime overlay не смешивался; исходный Hardened-Core архив оставлен без изменений.
- В CMake Stage32 сохранена регистрация нового GIF-ресурса. В Hardened-Core снимке эта регистрация удалена, поэтому его CMake нельзя было брать целиком для Stage33.
- Android `MainActivity`, серверные gateways, протоколы, Core, DevAgent и Unreal runtime не переписывались.
- MHR skeleton, anatomy, DNA/RigLogic, facial rig, Skin Weights и исходные 3D-ресурсы не изменялись.
- GitHub, Desktop Commander, удалённый сервер, push, PR, merge и deployment не использовались.

## Проверки

| Проверка | Результат |
|---|---|
| Входной Stage32 ZIP CRC | PASS — 3 568 записей |
| Python suites (`tests`, `tools/tests`, `tools/validation`, без `tests/blender`) | PASS — 717 тестов, 116 subtests |
| Qt/Android theme parity | PASS — 13 цветовых токенов и manifest theme |
| QML lexical delimiter check | PASS |
| Android colors XML parse | PASS |
| GIF resource declaration in CMake | PASS |
| `sh -n android/gradlew` | PASS |
| `android/gradlew` mode | PASS — 0755 |
| CMake Release configure | PASS |
| C++/DevAgent configured build | PASS — все собранные Ninja targets завершены |
| CTest excluding Landlock-dependent executor test | PASS — 129/129 |
| Full CTest | 129 PASS, 1 BLOCKED: контейнерное ядро не позволяет применить Landlock (`Landlock could not be applied`); код DevAgent не изменялся |

## Не проверено / ограничения среды

- Qt 6.2+ с Qt Network отсутствует; CMake отключил `automindai_gui`. Поэтому QML runtime, Qt moc/link для изменённого `ProfileController`, визуальная проверка окна и реальная загрузка GIF внутри Qt не запускались.
- Два Blender runtime теста исключены из общего Python collection, поскольку в обычном Python окружении отсутствует `bpy`.
- Android Gradle/APK build и тесты на физическом Android-устройстве не запускались в этой среде.
- Полный запуск DevAgent process executor, требующий Landlock, не подтверждён на этом ядре. Его рабочий код не затрагивался.

Этот пакет является проверяемым Stage33 source candidate, а не утверждением о готовом APK или подтверждённой production-сборке Qt GUI.
