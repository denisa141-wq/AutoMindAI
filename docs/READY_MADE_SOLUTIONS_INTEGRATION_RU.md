# Готовые решения для AutoMindAI — план безопасного объединения

Дата: 2026-12-17
Статус: аудит источников завершён частично; сторонний код ещё не переносился.

## Главное решение

AutoMindAI уже содержит собственный UE 5.6 companion plugin, Qt/C++ host, аутентифицированный loopback WebSocket, потоковое PCM-аудио, gaze events и MHR expression transport на 72 коэффициента. Не заменять этот контур вторым Unreal backend. Внешний plugin использовать как reference/provider candidate, а функции подключать через адаптеры к существующим контрактам.

## Самый перспективный донор: isundahl/LLM_Plugin

Репозиторий: https://github.com/isundahl/LLM_Plugin
Проверенные файлы: plugin README, AIQuickStart, integration.recipe.json, Build.cs, StarterModels и THIRD_PARTY_NOTICES.

- Текущая документация указывает UE 5.8 и 5.9, Win64; native binaries ориентированы на Windows.
- Plugin code Apache-2.0; при переносе сохранять LICENSE, NOTICE и attribution.
- Содержит llama.cpp runtime, character sessions/memory, routing, allow-listed tool calls, sherpa-onnx STT (Parakeet), Pocket TTS и microphone capture.
- Starter Core содержит около 3.33 GiB моделей/voice assets; source checkout не включает веса. CUDA — отдельный optional add-on.
- Parakeet и Pocket model assets указаны как CC BY 4.0; Gemma assets — Apache 2.0. Нужны notices, pinned revisions и hashes.
- UE 5.6 не заявлен как поддерживаемый. Нельзя подключать plugin целиком к AutoMindAI UE 5.6 до отдельной сборки и тестов.
- MetaHuman Live Link bridge является optional companion и не должен автоматически заменять текущую MHR expression систему.

### План совместимости

1. Сначала изучить только публичные provider interfaces и runtime contracts.
2. Сравнить LLM/STT/TTS API с текущими C++20 conversation/voice contracts.
3. Реализовать provider adapters внутри AutoMindAI, не импортируя второй WebSocket/session manager.
4. Для STT сначала провести офлайн benchmark Parakeet vs Faster-Whisper на одинаковом русском/английском тестовом наборе; Parakeet v3 поддерживает европейские языки, но точность русского и latency на целевом железе ещё не измерены.
5. Для TTS проверить русский язык, качество, latency, voice rights и CPU/GPU load. Pocket TTS нельзя объявлять заменой текущего голоса до теста.
6. Для LLM сравнить русский диалог, tool-call safety, memory isolation и задержку на целевом ПК.
7. Только после успешного UE 5.6 compile можно рассматривать port отдельных plugin modules; generated binaries из UE 5.8/5.9 не переносить.

## Остальные кандидаты

- `k5s9fczcr7-wq/3DHumanAvatar`: Apache-2.0 app, UE 5.7; local llama.cpp, Faster-Whisper, voice cloning, MetaHuman lipsync/gaze/gestures. Требует два платных Fab plugins и содержит third-party model/license caveats. Брать архитектурные идеи, не копировать целиком.
- `Charleeh/ecorche`: 634 named meshes, 198 bones, 362 muscle meshes; CC BY-SA 4.0. Только отдельный Blender reference layer. Нет rig/poses, мужская модель; не заменять MHR-126 и не переносить веса. Любые распространяемые производные требуют соблюдения ShareAlike.
- `companionintelligence/CI-MetaHuman`: C++ subsystem architecture and phoneme-timed face pipeline, но PolyForm Noncommercial 1.0.0 и UE 5.8. Только архитектурный ориентир, код не переносить в коммерчески пригодную ветку без отдельного разрешения.

## Сохранить неизменными

- Meta MHR v1.0.1 LOD0: 126 bones, canonical hierarchy, bind pose, morph targets and Skin Weights.
- Existing `AvatarFaceAnimationComponent`, `FaceCurveDriverComponent`, `MhrExpressionRuntimeComponent` and 72-coefficient expression transport.
- Qt/C++ host as orchestration/control plane; Unreal remains avatar presentation/runtime.
- Existing loopback authentication, session ownership and fail-closed behavior.

## Запреты

- Не копировать код, веса или модели с неясными/несовместимыми лицензиями.
- Не делать UE 5.8/5.9 plugin бинарной зависимостью UE 5.6.
- Не дублировать microphone capture, dialogue router, session manager или запись facial curves.
- Не менять production skeleton, bind pose, morph targets, geometry или skin weights без отдельного доказанного regression test.
- Не выдавать потенциальную поддержку русского языка за проверенную точность.

## Критерий допуска переноса

Отдельный небольшой PR: pinned upstream commit, сохранённые LICENSE/NOTICE, SBOM/provenance, UE 5.6 compile, unit/integration tests, измерения latency/quality и regression checks, подтверждающие неизменность MHR-126 и facial pipeline.
