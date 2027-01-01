# AutoMindAI — журнал изменений

## 2027-01-01 — Интеграция Android voice/chat/history/avatar и актуализация mainline
- **База GitHub:** PR #539 (avatar foundation), #541 (Android module inventory) и #557 (source manifest после avatar merge) слиты в `main`; последний учтённый main commit — `c9ddc7a65b6f7d60dd529f7198ac0906c879c47c`.
- **Аватар:** общий renderer-neutral presentation state связывает Canvas 2D и Filament MHR; есть emotion/gaze/blink/viseme inputs, lifecycle/power policy и reviewed morph mapping. Production phoneme timestamps и live Bevy transport не подключены.
- **Единый prompt:** из PR #555 взят общий `AutoMindAiSystemPrompt.GENERAL` для cloud failover и local Qwen3; JNI prompt приведён к той же общей роли. Автомобильная диагностика не является специализацией общего чата.
- **Голос:** AudioRecord PCM16LE mono 16 kHz, VAD endpointing, Faster-Whisper HTTPS gateway и Android SpeechRecognizer fallback; Qwen3-TTS gateway и Android TextToSpeech fallback. Добавлено завершение/отмена одноразового захвата микрофона при `MainActivity.onStop()`.
- **История:** `ConversationHistoryStore` на SQLite хранит до 200 последних turn pairs; conversation context ограничен для передачи в модель.
- **Интеграция:** PR #558 объединяет голос, общий чат и историю. После появления новой версии `main` с manifest PR #557 обнаружен только один конфликт (`FILE_MANIFEST.txt`); он разрешён генератором из объединённого git index. Android-код и docs merge прошли без других конфликтов. Требуется опубликовать обновлённый PR head и дождаться GitHub CI.
- **Android проверки:** `testDebugUnitTest` — 204/204; `assembleDebug` и `assembleDebugAndroidTest` успешны; debug APK signature v2 verified; Python avatar contract — 16/16. `connectedDebugAndroidTest` не засчитан: TCG AVD не завершил первый boot, PackageManager не поднялся и APK install завершился `PackageManagerInternal.freeStorage` NPE; тестовые assertions не запускались.
- **Backend:** PR #553 добавляет authenticated Chat Gateway; локальные mock-contract tests: Speech 9/9, Memory 34/34, Chat 22/22; compileall, manifest и diff checks прошли. Production endpoint/provider secrets не настроены и не проверены.
- **DevAgent:** PR #98 с isolated Candidate Snapshot/Patch Verifier слит в DevAgent main; Linux и Windows GitHub checks прошли.
- **Сервер:** Termalin использовался как build host. Старые checkout с чужими/незакоммиченными изменениями не тронуты; deployment на production server не заявляется.

## 2027-01-01 — Документация и исходный аудит
- PR #541 слит squash-коммитом `f6e61d8f1d39a7e1a780d7a4aba082b40844fbfd` после успешных CI checks.
- PR #557 обновил `FILE_MANIFEST.txt` после avatar merge; это обновление включено в базу текущей Android-интеграции.

## 2027-01-01 — DevAgent
- PR #98 слит squash-коммитом `92fca63d56e25ac5d74005bd56e8fb22027c4c78`; встроен isolated Candidate Snapshot/Patch Verifier. Ubuntu и Windows GitHub CI jobs завершились успешно.
