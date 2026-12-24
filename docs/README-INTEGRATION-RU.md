# AutoMindAI — интеграционный пакет hardening

Базовая версия GitHub main: `b8feae946899fe1943345e219cef5ed72cb40656` (проверена 2026-12-24).
Целевая ветка: `integration/hardening-2026-12-24`.

## Состав

- Audio Session Protocol: строгая проверка JSON/полей/типов/ID, cancel, тесты.
- Android TTS: SpeechText/VoiceOutput, chunking, generation IDs, cancellation, callbacks. Это Android TextToSpeech fallback, не Qwen3-TTS и не MetaHuman viseme pipeline.
- ECU Binary Inspector: только чтение BIN; без записи, patch, checksum write, flash или ECU transport.
- Qwen3-TTS worker hardening: строгий IPC, ограничения размеров, UTF-8 и защита временных WAV.
- `qa/`: standalone verification harnesses, где они поставлялись.

## Важно перед публикацией

Этот пакет объединяет ранее проверенные локальные overlay-изменения, но **не является подтверждением полной совместной сборки**. Android Gradle/APK, физическое Android-устройство, Qt/C++ сборка Qwen и реальный Qwen inference не были проверены. UE 5.6 Editor Runtime также не проверялся.

В `integration/` лежат отдельные изменения `MainActivity.kt` и `AndroidManifest.xml`. Два патча `MainActivity` относятся к разным областям одного файла. Их нужно применять последовательно к указанной базовой версии и затем проверить итоговый diff. Не заменяйте MainActivity целиком файлом из архива.

## Как передать пакет для интеграции

1. Скачайте ZIP целиком.
2. Загрузите этот ZIP обратно в текущий чат как вложение.
3. После загрузки пакет можно распаковать, сопоставить с точным GitHub main, применить патчи, выполнить общие тесты и подготовить PR.
4. Не загружайте файлы напрямую в `main`. Слияние выполняется только через PR после CI.

MHR-126 skeleton, anatomy и Skin Weights не изменяются этим пакетом.
