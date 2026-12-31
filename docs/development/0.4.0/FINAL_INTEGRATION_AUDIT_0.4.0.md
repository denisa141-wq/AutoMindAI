# AutoMindAI 0.4.0 — интеграционный аудит

Дата проверки: 2026-12-29
Рабочая копия: независимая среда; GitHub не использовался.

## Статус восьми этапов

| № | Этап | Статус | Что подтверждено / что остаётся |
|---|---|---|---|
| 1 | Локальная Qwen3 / llama.cpp | Частично реализован | JNI/runtime, GGUF policy и CMake local-source override присутствуют. Linux x86_64 JNI shared library собрана; host JVM smoke test подтвердил version, безопасный отказ на vocabulary-only GGUF, отказ generate без загруженной модели и unload. Полная загрузка модели, Android NDK-сборка и inference на телефоне не проверены. |
| 2 | Единый оркестратор и failover | Частично реализован | MainActivity использует embedded local model -> local HTTP -> cloud fallback. Отдельный независимый orchestrator component и полная проверка сценариев не завершены. |
| 3 | Faster-Whisper STT | Серверный адаптер реализован, runtime не подтверждён | FastAPI gateway и unit tests проходят. Live inference и подключение к Android UI не подтверждены. |
| 4 | Qwen3-TTS | Серверный адаптер реализован, runtime не подтверждён | Qwen3-TTS adapter и API tests проходят. Live GPU inference и Android playback integration не подтверждены. |
| 5 | Память PostgreSQL + Qdrant | Частично реализована | Memory API, server-side embeddings, Compose и Android gateway присутствуют. Реальный deploy PostgreSQL/Qdrant и end-to-end chat memory не проверены. |
| 6 | Эмоции / поведение / аватар | Частично реализовано | Локальный mood analyzer, avatar relay client и presentation contracts присутствуют. UE5.6 avatar runtime и viseme/audio sync не проверены. |
| 7 | Безопасность и автономность | Частично реализовано | Android Keystore credentials, bearer auth gateways, local-first policy и workload controller присутствуют. Полный security audit, offline device run и threat-model verification не завершены. |
| 8 | Интеграция, тесты, APK | Не завершён | Серверные unit tests: актуальная повторная проверка Stage 10 — 15/15 (Speech Gateway 6/6, Memory Gateway 9/9). Android Gradle build не выполнен: Gradle wrapper download ранее блокировался отсутствием DNS/network. APK не собран. |

## Фактически выполненные проверки

- `server/speech_gateway/tests`: 6 passed.
- `server/memory_gateway/tests`: 9 passed (актуальная проверка Stage 10; ранее в Stage 4/5 было 5).
- Итого серверные тесты: 15 passed (актуальная проверка Stage 10).
- Добавлен `server/run_tests.py`, который запускает оба набора в отдельных процессах и предотвращает конфликт одинаковых имён Python-пакетов `app`.
- `python -m compileall` для серверных Python-модулей: прошёл.
- Добавлены отдельные методы безопасного хранения токенов Speech Gateway и Memory Gateway в Android Keystore. Kotlin compile недоступен в текущей среде.
- Python syntax/compile проверка серверных модулей выполнялась ранее и прошла.
- CMake configure-only проверка с тестовым stub llama.cpp checkout ранее прошла. Это не является Android NDK compile.
- ZIP integrity проверяется для этого архива отдельно.

## Ограничения текущей среды

- `gradle` и `kotlinc` не установлены; Gradle wrapper не смог скачать Gradle из-за отсутствия сетевого DNS.
- Linux x86_64 JNI shared library собрана; `ldd` зависимости разрешены, четыре JNI exports сверены с Kotlin, host JVM smoke test load/version/unload PASS.
- Android NDK/device runtime не доступен для достоверной сборки и запуска.
- Не проверены реальные локальные Qwen3 inference, Faster-Whisper inference, Qwen3-TTS inference, PostgreSQL/Qdrant deploy и Android-to-server end-to-end.
- Unreal Engine 5.6 Editor/runtime и физическое Android-оборудование здесь недоступны. Эти проверки НЕ отмечены как пройденные.
- Скелет, анатомия и Skin Weights не изменялись.

## Состав пакета

Включены Android source, native C++/CMake, unit/instrumentation tests, speech gateway, memory gateway, конфигурации и предыдущие технические отчёты. Секреты и реальные токены не добавлялись.

## Вывод

Это единый интеграционный исходный пакет AutoMindAI 0.4.0, а не подтверждённый финальный APK/release. Для статуса «готово» необходимы Android NDK/Gradle build, установка и тест на целевом телефоне, live model inference, развёртывание gateway и end-to-end проверка.

## Дополнение Stage 11 — 29.12.2026

- Kotlin CLI compiler `kotlinc` обнаружен и использован для отдельного smoke harness: GGUF header policy, HYBRID admission plan, отказ для CLOUD_PREFERRED и экранирование ChatML-префиксов — PASS. Это ограниченная проверка выбранных чистых Kotlin-компонентов, а не сборка Android-приложения.
- Повторная Linux x86_64 native build — PASS.
- Повторный запуск `server/run_tests.py` — 15/15 PASS.
- Проверен путь локальной модели: app-private `filesDir/models/...`, передача в JNI через абсолютный файловый путь; `content://` URI в текущем JNI-пути не используется.
- Android SDK/NDK, Android platform `android.jar` и рабочая Gradle-сборка по-прежнему отсутствуют. APK и Android runtime не подтверждены.

## Stage 13 — model provisioning audit

The Qwen3 0.6B Q8_0 downloader's pinned revision, file size (639,446,688 bytes), and SHA-256 were checked against the upstream Hugging Face file record and match the project constants. A host-side Kotlin smoke harness passed for the production model admission policy, prompt escaping, manager reuse and cloud-preferred fallback. Speech and Memory gateway tests passed 15/15; the Linux x86_64 native library rebuilt and exports all four JNI methods. This does not validate Android packaging, ARM64 execution, full model loading, or inference on a phone. No APK is declared ready. See `DEVELOPMENT_AUDIT_0.4.0_STAGE13_MODEL_AUDIT.md`.

## Stage 14 — Android runtime lifecycle audit (2026-12-29)

Static review covered embedded inference serialization, bounded task queues, profile-update coalescing, model download/install rollback, SHA-256 verification, JobService/receiver declarations, and thermal monitor lifecycle. The implementation contains bounded execution and staged model installation with rollback. A remaining hardening caveat is that `QwenModelDownload.isInstalled()` trusts a cached marker plus file length and modification time; same-size tampering with preserved timestamp would only be caught by the full SHA-256 verification path. No code change was made because safe correction requires asynchronous startup admission and Android regression coverage. Android Gradle tests remain blocked: Gradle 9.9.4 download failed due DNS resolution of services.gradle.org; SDK/NDK and device tests remain unavailable.

## Stage 15 — pinned Qwen integrity enforcement (2026-12-29)

The native loading boundary now re-hashes the provisioned Qwen model and checks its exact pinned size before passing it to JNI. Cached file length, modification time, preference values, and the sidecar marker are no longer sufficient to authorize native loading of the pinned Qwen filename. The same helper is used by the installed-model verifier. A regression unit test covers same-length content replacement. Full Android Gradle tests remain blocked because the wrapper distribution cannot be downloaded in this environment; Android NDK/device inference remains unverified. See `DEVELOPMENT_AUDIT_0.4.0_STAGE15_INTEGRITY_FIX.md`.
