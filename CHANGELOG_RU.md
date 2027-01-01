# История изменений AutoMindAI

## 2027-01-01 — Backend Gateway

- Добавлен Chat Gateway с OpenAI-compatible endpoint `/v1/chat/completions`.
- Provider API key и upstream model хранятся на серверной стороне; Android использует отдельный bearer token.
- Добавлены HTTPS-only upstream policy, запрет redirects, ограничения запросов/ответов/токенов и sanitization upstream errors.
- Добавлено 22 теста Chat Gateway; общий локальный набор Speech + Memory + Chat: 65/65 passed.
- Общий runner `server/run_tests.py` расширен на три gateway.
- Добавлена документация Backend и Android connection contract.

## 2027-01-01 — Backend CI

- Подготовлены Speech и Memory Gateway contract tests для отдельного GitHub Actions workflow.
- Sentence Transformers загружается только при первом реальном embedding inference, а не при импорте API.
- PR #550 закрыт как дублирующий; единый PR #553 включает CI, Chat Gateway и lazy-load fix.
- PR #553 перебазирован на актуальный `main`; GitHub Actions запущены, результаты ещё ожидаются.


## 2027-01-01 — Android APK / общий чат / голос / background service

- PR #539 слит в main (merge `20fc3fa60a5c9878484359d864296c9c330cec41`): Android voice/avatar foundation и сохранение lifecycle 2D/3D.
- PR #558 открыт на текущем main, head `64c4d6ec4cba8e2e147e44046ccc71e910a42d05`: интеграция общего prompt, Android chat/providers, foreground voice и SQLite history.
- PR #563 открыт как Draft поверх #558, head `38b61f49c74117c42acbe137bf39a15ee89e4d70`: microphone foreground service, notification Stop/Open, SpeechRecognizer ru-RU, Faster-Whisper PCM16 fallback, Qwen3-TTS/Android TTS, bounded retries и manifest/provider tests.
- Подтверждённые локальные проверки: 211/211 Android unit tests; debug APK и instrumentation APK собраны; JNI arm64-v8a/x86_64; Python avatar contracts 16/16; FILE_MANIFEST и git diff check прошли.
- ADB установил оба APK на Android API 35; MainActivity запущена и стала top-resumed.
- Focused instrumentation вернул `shortMsg=Process crashed`; TCG AVD без KVM работал с системными ANR и использовался параллельными тестовыми job. Connected instrumentation остаётся непроверенной.
- GitHub Actions для актуальных head #558/#563 queued/pending; слияние не выполнялось.
- Не проверены физический микрофон/динамик, реальные provider credentials, external STT/TTS gateways, GGUF inference и фоновый режим на физическом Android.
