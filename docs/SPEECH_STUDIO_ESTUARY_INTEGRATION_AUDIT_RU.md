# Аудит Speech Studio и Estuary Unreal SDK для AutoMindAI

Дата: 2026-12-17
Статус: source review завершён; интеграция в production не выполнена.

## Краткий вывод

**Speech Studio — кандидат на ускорение локального русского STT/TTS и стенд для сравнения голосовых движков.**
Репозиторий: https://github.com/timoncool/speech-studio
Код приложения заявлен под MIT. Модели и сторонние библиотеки имеют собственные лицензии; LICENSE прямо ограничивает свою область кодом приложения. Нельзя считать все скачиваемые модели MIT.

Подтверждённые в README интерфейсы:
- локальный MCP endpoint на `127.0.0.1:8797/mcp`;
- OpenAI-compatible audio API: `POST /v1/audio/speech`, `POST /v1/audio/transcriptions`, `GET /v1/models`;
- модели и движки загружаются самим приложением, не требуют встраивать Python;
- заявлены Parakeet TDT v3/Ultra, CrisperWhisper 2.0 turbo, Qwen3-TTS, Supertonic 3 и другие движки;
- русский язык — одна из основных заявленных задач, включая ударения, «ё», числительные и омографы.

### Как использовать без дублирования AutoMindAI

1. Сначала использовать Speech Studio как независимый локальный benchmark и ручной инструмент для оценки русской речи, не как runtime dependency.
2. Проверить OpenAI-compatible audio API на loopback: доступ только через localhost, отсутствие сетевого bind, авторизация/проверка origin, ограничения размера аудио, timeout, остановка сервера при закрытии приложения.
3. Сравнить его ASR с Faster-Whisper на одном и том же тестовом корпусе: WER/CER, задержка до первого текста, real-time factor, CPU/RAM/VRAM, поведение при шуме и автомобильной речи.
4. Сравнить TTS с Canora/Piper/Qwen3: русская артикуляция, ударения, имена/технические термины, потоковая задержка, interrupt/cancel, качество на CPU и GPU.
5. Если API проходит проверку, реализовать небольшой необязательный Qt HTTP provider adapter к существующим voice contracts. Не переносить UI, MCP server, microphone capture, LLM router или memory из Speech Studio.
6. Сохранить Faster-Whisper и текущий TTS как fallback. Не включать сторонний runtime автоматически и не отправлять аудио в облако без явного согласия.

### Ограничения

- В README приведены производительные результаты на RTX 4090; это не подтверждает производительность на компьютере пользователя.
- Русская поддержка заявлена автором, но нужна собственная сравнительная оценка.
- Release binaries и downloaded engines/models требуют отдельной проверки происхождения, хэшей, лицензий и состава.
- Перед включением в поставку проверить транзитивные лицензии, SBOM, подписи релизов и политику обновлений.

## Estuary Unreal Engine SDK — не переносить целиком

Репозиторий: https://github.com/estuary-ai/estuary-unreal-engine-sdk
Код SDK — MIT, но текущая архитектура плохо подходит AutoMindAI:

- обязательный Socket.IO transport к Estuary gateway, то есть внешний backend, а не автономный локальный контур;
- Runtime Audio Importer из Fab — отдельная зависимость;
- ARKit-52 facial output отличается от AutoMindAI MHR expression transport на 72 коэффициента;
- Live Link face writer пересекается с уже существующими `AvatarFaceAnimationComponent`, `FaceCurveDriverComponent` и `MhrExpressionRuntimeComponent`;
- LiveKit optional, но не нужен для текущего authenticated loopback Qt-to-UE control plane.

Разрешено брать только изолированные идеи по audio-clock synchronization и streaming ring buffer после проверки кода. Не импортировать SDK, Socket.IO transport, gateway/session logic, ARKit-52 mapping или face animation writer.

## NVIDIA Audio2Face-3D — основной UE facial experiment

Официальная коллекция: https://github.com/NVIDIA/Audio2Face-3D

Официально опубликован UE plugin для UE 5.5/5.6, C++ source под MIT. Модельные веса и sample assets имеют отдельные лицензии. Проверять только на disposable copy/отдельной calibration scene; затем экспортировать animation output и отдельно проверить mapping к существующим 72 expression coefficients. Не допускать второго активного face-curve writer.

## Порядок экспериментов

1. Speech Studio API security and compatibility smoke test.
2. Russian ASR/TTS benchmark vs current providers.
3. Audio2Face-3D UE 5.6 compile and isolated sample test.
4. Only then create additive provider/curve adapters with unit and integration tests.

## Инварианты AutoMindAI

- MHR v1.0.1 LOD0 remains exactly 126 canonical bones with unchanged hierarchy, bind pose, morph targets and Skin Weights.
- Keep existing Qt/C++ host and authenticated loopback WebSocket.
- Keep one active face-curve writer.
- Local inference remains possible offline; cloud services stay opt-in.
- No third-party model or binary is copied into production without pinned source, hash, license and reproducible validation.

## Дополнительные кандидаты, найденные 2026-12-17

### sherpa-onnx — приоритетный C++ speech-runtime benchmark

Репозиторий: https://github.com/k2-fsa/sherpa-onnx

- Поддерживает offline/streaming ASR, TTS, VAD, diarization, speech enhancement, keyword spotting и forced alignment.
- Есть C/C++ API и поддержка Windows, Linux, Android и x86_64/ARM64.
- Это близкий по языку и платформам кандидат для Qt/C++ host.
- Использовать как optional backend/benchmark через существующие voice contracts. Проверить конкретные русские модели, лицензии каждой модели, бинарные зависимости и задержку на целевом железе.
- Не добавлять второй microphone capture или второй turn/session coordinator.

### whisper.cpp — альтернативный нативный ASR backend

Репозиторий: https://github.com/ggml-org/whisper.cpp

- C/C++ реализация Whisper, CPU/GPU/Vulkan пути, Windows и Android; подходит для оценки более компактного native deployment.
- Рассматривать только как benchmark/optional provider против Faster-Whisper. Не заменять текущий worker без измерения WER/CER, русского распознавания, RTF, памяти и качества на автомобильном шуме.

### DynaLM — дополнительный local LLM server

Репозиторий: https://github.com/dynalm-project/dynalm

- C++20, локальные GGUF модели, OpenAI-compatible API, Windows/Linux, Vulkan/CUDA и Apache-2.0 по заявлению репозитория.
- Может быть альтернативным inference endpoint для уже существующего openai_compatible_provider, без встраивания второго LLM runtime в Qt host.
- Перед использованием проверить pinned release, SBOM, GPU backend и модельные лицензии; не менять текущий provider по умолчанию.

### OpenTalking — только reference, не импортировать целиком

Репозиторий: https://github.com/datascale-ai/opentalking

- Полный digital-human pipeline: LLM/STT/TTS, session state, interruption, subtitles, WebRTC и model backends.
- Полезен для сверки сценариев и API contracts, но его WebRTC/WebUI/session orchestration дублируют существующий AutoMindAI control plane. Не переносить полный стек до отдельного аудита лицензии, зависимостей и архитектурного перекрытия.

### Sonia Assistant — код не переносить

Репозиторий: https://github.com/grigio/sonia-assistant

- Reference по full-duplex audio, barge-in, turn detection и tool gating.
- Репозиторий заявляет GPL-3.0 и построен вокруг TypeScript/Bun и внешних audio.cpp services; не копировать код в AutoMindAI. Допустимо изучать общие архитектурные идеи без заимствования кода.

## Обновлённый приоритет сокращения сроков

1. sherpa-onnx: короткий native C++ proof-of-concept и русский benchmark рядом с Faster-Whisper.
2. Speech Studio: проверить локальный API как быстрый benchmark UI/engine, не как обязательную runtime dependency.
3. whisper.cpp: проверить, даёт ли native worker выигрыш в поставке и ресурсах.
4. DynaLM: сравнить через существующий OpenAI-compatible provider, если текущая модельная инфраструктура требует альтернативы.
5. Audio2Face-3D: отдельная UE 5.6 calibration scene; никаких изменений production MHR rig/weights.
6. OpenTalking/Sonia/UnrealVoiceAgent: архитектурные references; не переносить дублирующие control/session/audio layers.

Для всех кандидатов решение о переносе принимается только после pinning upstream commit, проверки кода и лицензий, воспроизводимой сборки, русского тестового набора и сравнения CPU/RAM/VRAM/latency. Benchmark claims из README сторонних проектов не считаются результатом AutoMindAI.
