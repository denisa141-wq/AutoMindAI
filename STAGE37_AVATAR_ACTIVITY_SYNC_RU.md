# AutoMindAI 0.4.0 — Stage37: синхронизация активности аватара

Дата: 2026-12-31
База: локальный Stage36 checkpoint `146fb9f` (Stage36 voice output hardening).

## Обнаруженные проблемы

1. События `chat.busyChanged` могли сбросить активность `Speaking`, пока TTS уже воспроизводил ответ. Результат зависел от очередности queued-событий Qt.
2. Состояние микрофонного захвата не передавалось в `AvatarPresentationBridge`; аватар оставался `Idle` вместо `Listening`.
3. Подготовка STT worker и транскрибирование не имели единого отображения в активности аватара.
4. Во время синтеза TTS аватар мог временно показывать `Idle`, если ChatController уже завершил генерацию текста.

## Реализовано

- Добавлен арбитраж независимых источников активности: `speaking > (synthesizing || thinking) > listening > idle`.
- `AvatarPresentationBridge` хранит независимые флаги источников и пересчитывает состояние, а не напрямую перезаписывает его каждым сигналом.
- События STT `listeningChanged` и `busyChanged` синхронизируют состояние `Listening`/`Thinking`.
- TTS входит в `Thinking` на этапе синтеза и переходит в `Speaking` после подготовки audio sink; остановка/отмена очищает флаги.
- Для логики приоритетов добавлен Qt-независимый заголовок `src/avatar/activity_arbiter.hpp` и отдельный CTest.
- В Qt bridge regression test добавлены проверки приоритетов и возврата к нижестоящим активным состояниям.
- Созданы резервные копии изменённых файлов Stage36 в `.local-backups/stage37-avatar-activity/` до Stage37-изменений.

## Проверки

- Python project tests: 738 passed, 116 subtests passed; резервные копии, Blender-runtime и сторонний llama.cpp test tree не включались в этот pytest запуск.
- Stage37 activity / Stage36 voice / viseme static contracts: 9 passed.
- Speech Gateway: 9/9; Memory Gateway: 34/34.
- `python -S -m compileall -q server`: PASS.
- CMake Release configure: PASS.
- Новый `avatar_activity_arbiter_tests`: build PASS; CTest 1/1 PASS.
- Полная Release C++/DevAgent сборка: PASS; `automindai`, `automindai-devagent` и все зарегистрированные non-Qt тестовые цели собраны; контрольный `ninja` вернул `no work to do`.
- Полный CTest: 130/131 PASS. Единственный непрошедший `automindai_restricted_process_executor_tests` требует работающего Landlock; прямой syscall probe в контейнере вернул `ENOSYS`. Отдельная fail-closed regression проверка прошла; без Landlock разрешённый запуск намеренно блокируется.
- CTest без Landlock-зависимого теста: 130/130 PASS.

## Ограничения

- Qt 6.2+ Network SDK отсутствует; `automindai_gui`, Qt bridge regression target и QML runtime не компилировались/не запускались.
- Android APK и физическое устройство не проверялись; Stage37 меняет Qt desktop/companion activity pipeline, а не Android UI.
- Полная C++/DevAgent сборка проверена; нативные цели собраны. Qt GUI слой остаётся не скомпилированным из-за отсутствующего Qt SDK.
- GitHub, Desktop Commander, сервер и production deployment не использовались.
- DevAgent, Unreal исходники, MHR/anatomy, skeleton, Skin Weights и DNA/RigLogic не изменялись.

## Результат

Stage37 — локальный исходный кандидат для дальнейшего Qt/companion тестирования, не APK и не release-approved merge.
