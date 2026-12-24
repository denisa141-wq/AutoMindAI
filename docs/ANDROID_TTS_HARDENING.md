# Android TTS hardening

## Scope

This change replaces the old static `VoiceOutput` bookkeeping with an instance-scoped controller and adds a safer text normalizer/chunker. It does not replace Faster-Whisper, Qwen3-TTS, the desktop C++ audio protocol, or `AndroidSpeechPresentationContract`.

## MainActivity integration

The accompanying `MainActivity.integration.patch` targets the current `android/app/src/main/java/com/automindai/MainActivity.kt` structure:

- add `private val voiceOutput = VoiceOutput()` next to the existing TTS fields;
- after `setLanguage(Locale("ru", "RU"))` succeeds, call `voiceOutput.prepare(engine)`;
- replace the direct `engine.speak(...)` call with `voiceOutput.speak(text)`;
- call `voiceOutput.close()` before `TextToSpeech.shutdown()` in `onDestroy()`.

The patch marks TTS unavailable when the Russian language data is missing or unsupported. The controller chooses the highest-quality installed offline Russian `Voice` when the Android engine exposes one. If no suitable offline voice is exposed, Android's selected voice remains in use.

## Request lifecycle and concurrency

- Every call to `speak()` receives a monotonically increasing generation.
- Every utterance ID contains that generation and its chunk index.
- A new generation invalidates callbacks from older speech before the old TTS queue is stopped.
- Per-chunk completion is idempotent: the first done/stop/error callback removes the chunk; duplicate callbacks are ignored.
- Callback delivery is serialized on the Android main looper and rechecks the generation at delivery time.
- `stop()` invalidates the active generation immediately; `close()` additionally detaches the listener and rejects future speech.
- The caller owns `TextToSpeech.shutdown()`; `VoiceOutput.close()` does not shut down an engine it does not own.

## Text normalization

`SpeechText` removes Markdown formatting, replaces fenced code with a short spoken placeholder, preserves Markdown link labels and image alt text, replaces raw URLs with “ссылка”, and chunks by sentence/clause/word boundaries. It measures the Android TTS input limit in UTF-16 code units and avoids splitting surrogate pairs.

## Avatar and protocol boundary

The controller exposes callbacks for speaking state, `onRangeStart` text fragments, utterance start and errors. The current main-branch Android `MainActivity` does not expose a connected avatar view/controller callback target. Therefore this patch does not invent an Android-to-Unreal transport or emit `speech.started`/`speech.visemes` without an authenticated companion session and sequence source. The existing `AndroidSpeechPresentationContract` remains unchanged.

`onRangeStart` is a refinement signal, not phoneme/viseme output. Availability and timing depend on the Android TTS engine/voice. The 3D MetaHuman viseme path and Qwen3-TTS streaming path remain separate integration work.

## Verification

The verification harness compiles production Java against minimal Android API stubs and exercises generation invalidation, stale callbacks, range callbacks, duplicate completion, stop, close, and engine errors. This is not a substitute for Android Gradle compilation or a physical-device TTS test.
