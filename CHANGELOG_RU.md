# AutoMindAI — журнал изменений

## 2027-01-01 — Непрерывный голосовой диалог Android
- **Направление:** APK / Voice / интеграция.
- **Ветка / PR:** `feat/android-faster-whisper-continuous-voice-v2-20270101`, https://github.com/denisa141-wq/AutoMindAI/pull/546.
- **Последний commit:** `3ecc642995dc2c517d374a2ed0f3cf16c424fadd`.
- **Изменения:** голосовой режим при настроенном HTTPS Speech Gateway переключён на AudioRecord PCM16LE 16 кГц; добавлен VAD endpointing по тишине; распознанная фраза автоматически отправляется в AI pipeline; Qwen3-TTS синтез отменяется при остановке; добавлена проверка авторизации/статуса Speech Gateway; обновлены тесты и документация.
- **Проверки:** исходники и API-контракт просмотрены в GitHub. GitHub Actions для последнего head запущены и находятся в очереди; итоговых результатов пока нет. Android Gradle build и физическое устройство не проверены.
- **Риски / замечания:** реальная работа зависит от доступного HTTPS gateway, bearer token, загруженных моделей и TLS. WebSocket chat client отдельно не имеет bearer auth/автопереподключения. 3D lip-sync пока тестовый jaw morph.
- **Следующий шаг:** получить CI результат, исправить сборочные ошибки, проверить gateway status и полный разговор на Android устройстве.

