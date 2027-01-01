# AutoMindAI — журнал изменений

## 2027-01-01 — Android voice/chat/history/avatar поверх backend main
- PR #558 обновляется поверх актуального `main` после слияния Chat Gateway #553 (`d736704474254f7e5e61681dd522dc291bc64c6e`).
- Голос: AudioRecord PCM16LE mono 16 kHz, VAD endpointing, Faster-Whisper HTTPS Speech Gateway, Android SpeechRecognizer fallback, Qwen3-TTS и Android TextToSpeech fallback; one-shot capture отменяется при `MainActivity.onStop()`.
- Текстовый чат использует общий `AutoMindAiSystemPrompt.GENERAL` для cloud/local и JNI; `ConversationHistoryStore` SQLite хранит до 200 последних пар user/assistant turns.
- Общий renderer-neutral presentation state связывает Canvas 2D и Filament MHR; есть emotion/gaze/blink/viseme inputs, lifecycle/power policy и reviewed morph mapping. Production phoneme timestamps и live Bevy transport пока отсутствуют.
- Безопасные части PR #560 перенесены выборочно, без копирования его устаревшего `MainActivity.kt`: voice/status strings вынесены в Android resources, placeholders локализуемы; добавлен legacy `fullBackupContent` рядом с Android 12+ `dataExtractionRules`. `allowBackup=false` сохранён; все private domains исключены.
- Source contracts обновлены: resource ID assertions и фактические сообщения статуса аватара. Полный Python suite — 744 passed + 128 subtests.
- Android: `testDebugUnitTest` — 204/204; `assembleDebug`, `assembleDebugAndroidTest`, `lintDebug` завершились BUILD SUCCESSFUL; lint — 0 errors / 153 warnings. Debug APK signature v2 verified, 34 MB, SHA-256 `5ff4762446c83ae3050f637c0f22ad334ea66ea863fda6af8b823e7f08736eeb`.
- Connected Android instrumentation не засчитан: TCG AVD нестабилен, PackageManager пропадает, APK install завершался `freeStorage`/`Broken pipe`; ни один instrumentation assertion не запускался.

## 2027-01-01 — Backend Gateway
- Chat Gateway PR #553 слит в `main` commit `d736704474254f7e5e61681dd522dc291bc64c6e`.
- Добавлен OpenAI-compatible `/v1/chat/completions`; provider API key/model/upstream URL остаются на сервере, Android использует отдельный bearer token; включены HTTPS-only, запрет redirects, size/token/time/response limits и sanitized errors.
- Sentence Transformers переведён на lazy load при inference; Docker non-root и hardened Compose loopback-only.
- Speech Gateway: 9 tests; Memory Gateway: 34; Chat Gateway: 22; общий backend suite: 65/65 локально passed на mock transport. Реальные credentials, production TLS, server deployment и inference не подтверждены.

## 2027-01-01 — Документация, история и DevAgent
- PR #539 (avatar foundation), #541 (Android module inventory), #557 (manifest refresh) слиты в `main`.
- DevAgent PR #98 с isolated Candidate Snapshot/Patch Verifier слит в DevAgent main; Linux и Windows CI прошли.
- Старые Termalin рабочие деревья с локальными изменениями и резервными копиями не перезаписывались.
