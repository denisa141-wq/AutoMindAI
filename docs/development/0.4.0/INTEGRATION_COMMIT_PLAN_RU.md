# AutoMindAI 0.4.0 — единая интеграционная версия

## Цель
Свести Android-клиент, локальный runtime, speech gateway и memory gateway в один согласованный исходный tree, который переносится на сервер одним интеграционным commit.

## Состав текущего дерева
- Android app: UI, local-first/cloud fallback, GGUF/llama JNI, настройки, Keystore, голосовой ввод, voice output, федерация устройств, локальная SQLite-память.
- Speech Gateway: Faster-Whisper STT и Qwen3-TTS adapter, HTTP API, bearer auth, тесты.
- Memory Gateway: PostgreSQL + Qdrant API, embeddings adapter, bearer auth, Docker Compose, тесты.
- Интеграционные README и аудиты.

## Проверки этой итерации
- `python server/run_tests.py`: PASS, 15/15 (Speech Gateway 6/6, Memory Gateway 9/9; повторная проверка Stage 10).
- `python -m compileall -q server`: PASS.
- `./android/gradlew --offline :app:compileDebugKotlin`: BLOCKED — Gradle wrapper 9.9.4 отсутствует в локальном кеше; wrapper попытался получить дистрибутив с services.gradle.org, DNS недоступен.
- Android SDK/NDK и устройство: не подтверждены в этой среде.
- Реальные STT/TTS inference и развёртывание PostgreSQL/Qdrant: не подтверждены.
- UE 5.6 Editor/runtime и физическое оборудование: не проверялись.

## Ограничения интеграции
- Текущий `MainActivity` подключает Faster-Whisper для отдельного голосового ввода.
- Android playback пока использует Android TextToSpeech fallback. Наличие Qwen3-TTS gateway-клиента само по себе не означает, что Qwen3-TTS уже подключён к UI воспроизведения.
- `RemoteSemanticMemoryGateway` и локальная SQLite-память существуют, но полноценная автоматическая синхронизация/search-in-chat требует отдельной интеграции и end-to-end проверки.
- Скелет, анатомия и Skin Weights не менялись.

## Git и сервер
GitHub не используется. В этом каталоге создаётся локальный snapshot commit для фиксации единого дерева. Он не является merge в серверный `main`: для этого нужен доступ к точному серверному Git checkout и его истории. Переносимый bundle позволит сохранить этот snapshot, но его нельзя безопасно merge-ить в неизвестную историю без общего предка.
