# AutoMindAI 0.4.0 — Unified Integration Package

Единая рабочая копия Android-клиента и серверных speech/memory gateways.

## Быстрый обзор

- Android app: `android/`
- Speech gateway (Faster-Whisper + Qwen3-TTS adapters): `server/speech_gateway/`
- Memory gateway (PostgreSQL + Qdrant + multilingual embeddings): `server/memory_gateway/`
- C++ JNI / llama.cpp bridge: `android/app/src/main/cpp/`
- Технический статус и ограничения: `FINAL_INTEGRATION_AUDIT_0.4.0.md`

## Проверка серверных тестов

Запускать каждый пакет из его каталога, чтобы избежать конфликтов импортов между двумя разными пакетами `tests/test_api.py`:

```bash
python server/run_tests.py
```

Runner запускает каждый пакет в отдельном процессе, чтобы избежать конфликта Python-модулей `app`.

Ожидаемый результат в текущей проверенной среде: 6 + 5 тестов.

## Android build

Требуются JDK 17, Android SDK, NDK `27.2.12479018`, CMake `3.22.1` и доступный Gradle distribution. Версия приложения в Gradle: `0.4.0`. Реальная Android сборка в текущей среде не подтверждена; см. аудит.

## Важно

Не считать speech, TTS, memory, local inference или avatar live-интеграции подтверждёнными только по наличию адаптеров и unit tests. Все непроверенные runtime пункты перечислены в аудите.

## Android Faster-Whisper input

The chat composer now has a distinct `Запись → Faster-Whisper` action. Configure a trusted HTTPS Speech Gateway URL and bearer token under Connections and Settings. The token is stored using a dedicated Android Keystore key. Recording is foreground-only, mono PCM16LE at 16 kHz, bounded to 30 seconds / 960 KB, and is held in memory only. The recognized text is placed into the composer for review; the user still presses Send. The Android system recognizer remains as a separate fallback. This integration is source-level only until an Android APK build and device/server end-to-end test pass.

## Stage 4 — Android Qwen3-TTS playback
Android now prefers the authenticated Speech Gateway Qwen3-TTS endpoint for assistant speech and falls back to Android TextToSpeech if the remote service is unavailable. Generated audio is held in a temporary app-cache file for MediaPlayer and deleted after playback/failure/teardown. Runtime inference is not yet verified.

## Stage 5 — Android chat memory retrieval
Android chat now retrieves bounded context from local SQLite keyword search and, when configured, authenticated PostgreSQL/Qdrant semantic search. Remote failures degrade safely to local/offline chat. Automatic note synchronization to the remote store remains a separate unfinished task because it needs stable UUID mapping and conflict-safe tombstones.

## Android memory synchronization

The local SQLite knowledge store remains the offline source of truth. When the user explicitly enables remote memory synchronization and configures a valid Memory Gateway HTTPS URL/token, Stage 28 schedules delivery with Android WorkManager under a connected-network constraint. Retry timestamps and quarantine state remain in the existing SQLite queue. The knowledge screen shows aggregate quarantine counts and can release retry-exhausted transient events for an explicit retry; terminal stale-revision/owner-mismatch rejections are not blindly replayed. Android may defer background work under Doze, battery restrictions or force-stop. See `STAGE28-ANDROID-WORKMANAGER-SYNC-AUDIT.md` for checks and limitations.
