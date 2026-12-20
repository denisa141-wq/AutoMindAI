# AutoMindAI — аудит Training Gateway и подключения Qwen

Дата аудита: 2026-12-20  
Базовая ветка: `main`  
Проверенный HEAD: `1147b0149f54e174b454b7e7131c0d427d1db6d1`

## Итог

**Training Gateway и реальное обучение модели не подключены.** В репозитории есть безопасная инфраструктурная основа, offline-контракт траекторий и отдельные inference/voice-компоненты. Они не образуют работающий training pipeline.

**Qwen3-TTS и локальная Qwen LLM — разные подсистемы.** Qwen3-TTS 1.7B подключён как необязательный движок синтеза речи. Его worker не является LLM trainer и не передаёт обучающие данные в Agent Lightning.

## Проверенные компоненты

| Область | Фактическое состояние | Вывод |
|---|---|---|
| BackgroundJobStore | Durable queue, validation, checkpoints, process lock | Реализована основа хранения |
| LearningJobScheduler | ResourceTaskScheduler lease и memory budget | Реализован admission control |
| BackgroundJobService | C++20 worker, stop token, handler registry | Исполнитель существует, но production handlers не зарегистрированы |
| Job handlers | Research / KnowledgeIndex / Benchmark / CodeAnalysis доступны как типы; регистрация найдена только в тестах | Реальных обработчиков нет |
| Agent Lightning data contract | Offline JSONL validator/exporter, allowlist, synthetic-only по умолчанию, секреты/PII pattern rejection, duplicate-key rejection | Контракт экспорта есть |
| Rollout capture | Не найдено подключения к AgentOrchestrator/ConversationEngine для записи реальных или синтетических rollout | Не реализовано |
| Training Gateway | Не найдено реализации ITrainingGateway, API endpoint, auth/session policy или gateway worker | Не реализован |
| Trainer / Agent Lightning | Не установлен и не вызывается; отсутствуют rollout controller и training run | Не реализовано |
| Candidate evaluation / promotion | Нет полного holdout benchmark → approval proposal → immutable artifact → rollback контура | Не реализовано |

## Qwen и локальный мозг

1. `src/voice/qwen3_tts_voice_engine.*` и `tools/qwen3_tts_worker.py` реализуют отдельный процесс синтеза речи Qwen3-TTS. `docs/VOICE_ENGINE.md` описывает его установку, отдельное Python-окружение и ручное включение. Этот компонент не обучает LLM.
2. Для локального текстового inference в проекте есть общий `OnnxRuntimeGenAIProvider`, `LocalModelCatalog` и `HybridModelProvider`. ONNX Runtime GenAI выключен по умолчанию через `AUTOMINDAI_ENABLE_ONNXRUNTIME_GENAI=OFF` и требует отдельного SDK.
3. `HybridModelProvider` поддерживает локальный приоритет и облачный fallback, отключённый по умолчанию. Это правильная privacy-защита, но сам класс не доказывает, что конкретная Qwen LLM установлена, загружена и используется.
4. В коде не найдено явного Qwen LLM profile/descriptor или связи локального inference provider с trajectory capture/training. Generic ONNX GenAI provider потенциально может обслуживать совместимую экспортированную модель, но совместимость конкретной Qwen-модели не проверена.

## Безопасность и ограничения

- Экспортёр по умолчанию принимает только synthetic records. Creator-approved режим требует явного CLI-флага и approval ID.
- PII/secret detection эвристическая; она не гарантирует обнаружение всех персональных данных. Реальные разговоры, память, VIN/диагностика и credentials нельзя считать безопасными для передачи только на основании прохождения regex-фильтра.
- `SandboxManager` проверяет workspace/path/quota, но не обеспечивает OS-level изоляцию процессов и сети. До отдельного контейнерного/OS sandbox нельзя запускать Agent Lightning, загруженный код или произвольные trainer scripts на правах приложения.
- В текущем workflow `.github/workflows/agent-learning-contract.yml` выполняются только py_compile и unit tests exporter. Успех этого workflow не является доказательством запуска trainer или обучения.
- Изменения production weights, prompts, памяти, MHR rig, Skin Weights и Unreal assets должны оставаться за отдельным approval gate и иметь проверенный rollback.

## Рекомендуемый порядок реализации

1. **Trajectory capture v1:** подключить запись только синтетических тестовых эпизодов к существующим agent/tool result events. Не включать реальные пользовательские разговоры и автомобильные данные.
2. **C++ Training Gateway contract:** определить provider-neutral интерфейс и версионированный протокол; транспорт и remote upload выключены по умолчанию.
3. **Isolated Python gateway:** отдельное закреплённое окружение, loopback-only по умолчанию, аутентификация для remote режима, строгие лимиты payload/time/RAM/GPU, allowlist операций и журнал provenance.
4. **Agent Lightning adapter:** передавать только экспортированные и повторно валидированные synthetic trajectories; trainer не получает доступ к production files, credentials, ECU или Unreal assets.
5. **Qwen LLM inference profile:** выбрать конкретную Qwen instruct-модель и формат поставки, подтвердить ONNX Runtime GenAI compatibility и hardware budget. Отдельно проверить токенизацию, chat template, context limits, cancellation и streaming. Не путать этот профиль с Qwen3-TTS.
6. **Training experiment:** отдельная GPU-среда, фиксированный synthetic dataset и holdout set; получить candidate artifact + hash + метрики, затем proposal на creator approval. Не заменять production модель автоматически.

## Проверки и статус

- Выполнен read-only аудит исходников, CMake, тестов, workflow и проектной документации GitHub.
- Повторно успешно прошедшие тесты не запускались.
- На проверенном commit `1147b0149f54e174b454b7e7131c0d427d1db6d1` workflow `Agent learning trajectory contract` завершился success. `AutoMindAI CI` и `AutoMindAI Qt build` на момент аудита находились в progress; их итог здесь не утверждается.
- Локальная сборка C++/Qt, запуск ONNX GenAI с конкретной Qwen-моделью, GPU training run и проверка на целевом оборудовании в рамках этого read-only аудита не выполнялись.
- Unreal Engine 5.6 Editor/runtime пропущен по указанию владельца проекта; это не считается успешной проверкой.

**Заключение:** сейчас готова основа управления фоновыми заданиями и безопасный offline data contract. Реального обучения Qwen и Training Gateway нет. Следующий инженерный этап — synthetic trajectory capture + защищённый gateway contract, затем отдельная интеграция Agent Lightning на GPU-хосте.
