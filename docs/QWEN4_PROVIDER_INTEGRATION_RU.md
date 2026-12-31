# Qwen4 + Qwen3 — единый профиль AutoMindAI

Дата проверки: 31.12.2026.

## Принятая схема

- **Android offline:** Qwen3 0.6B Q8_0 GGUF остаётся локальной резервной моделью. Её закреплённые SHA-256, размер, загрузчик, llama.cpp JNI и аппаратная admission policy не заменяются Qwen4.
- **Сервер / desktop / основной облачный backend:** по умолчанию используется флагманский `qwen4-max` в Alibaba Cloud Model Studio. `qwen4-35b-a3b` оставлен альтернативой, если нужен открытый вес и собственный мощный сервер. Android и desktop используют общий OpenAI-compatible Chat Completions формат с отдельным хранилищем credentials; DevAgent пока остаётся контролируемым оркестратором задач, а его отдельный LLM Gateway ещё не подключён.
- **TTS:** Qwen3-TTS остаётся отдельным специализированным речевым runtime; его не следует переименовывать в Qwen4.

## Текущая модель и форматы

`qwen4-max` — актуальная облачная флагманская модель Model Studio, по умолчанию выбранная в AutoMindAI. Официальный Model Studio ID — `qwen4-max`; в Singapore доступны OpenAI Chat Completions и Responses APIs, image/video understanding, function calling, streaming и structured output. Текущий AutoMindAI transport intentionally uses non-streaming text-only Chat Completions; мультимодальная загрузка и tool-call цикл отмечены ниже как отдельные незавершённые интеграции.

Открытая self-hosted альтернатива — `Qwen/Qwen4-35B-A3B`, API ID `qwen4-35b-a3b`: MoE с 35B параметрами и примерно 3B активных на токен, 1M context window. Для неё опубликован GGUF от `ggml-org`; он требует llama.cpp с архитектурой `qwen4_moe`. Это отдельный серверный вариант, он не заменяет Android Qwen3 0.6B.

GGUF-пакет открытой Qwen4-35B-A3B включает крупную PLE таблицу: опубликованные размеры — около 27.9 GB для Q2_K, 32.9 GB для Q4_K_M и 49 GB для Q8_0. Для запуска также нужен запас под runtime, KV cache, vision encoder и ОС. Поэтому эта модель не поставляется в APK и не должна подменять телефонную Qwen3 0.6B. На текущем 30-GiB build host локальный запуск Qwen4-35B-A3B не считается безопасным/подтверждённым; для него нужен более ёмкий сервер или managed Qwen4-Max API.

## Qwen4 Model Studio — Singapore

Рекомендуемый API base URL имеет workspace-specific форму:

```text
https://{WorkspaceId}.ap-southeast-1.maas.aliyuncs.com/compatible-mode/v1
```

Модель по умолчанию:

```text
qwen4-max
```

Открытая self-hosted альтернатива:

```text
qwen4-35b-a3b
```

Workspace ID берётся в Model Studio Console → выбранный регион → значок информации в правом верхнем углу. Документированные примеры имеют префиксы `llm-` (Default Workspace) и `ws-` (sub-workspace); приложение проверяет этот формат перед созданием URL.

API key создаётся в Model Studio именно для региона Singapore (`ap-southeast-1`). Ключи и base URL разных регионов не взаимозаменяемы. В Android Settings поле Workspace ID и кнопка «Применить профиль Qwen4 · Singapore» формируют endpoint; поле API key остаётся зашифрованным Android Keystore. На чистой установке cloud URL изначально пустой: локальная Qwen3 работает без Workspace ID и интернета; Qwen4 включается только после явного применения профиля. Для существующих установок со старым сохранённым cloud key прежний endpoint/model сохраняются до явного переключения. Можно использовать другой OpenAI-compatible HTTPS endpoint, указав его base URL/model/key.

Не использовать устаревающий общий `dashscope-intl.aliyuncs.com` как новый production endpoint: Alibaba рекомендует переходить на workspace-specific domain; shared DashScope domain находится в maintenance mode с 30.09.2026.

## Совместимость API в AutoMindAI

Desktop Qt использует общий C++ `OpenAICompatibleProvider`; новый install profile задаётся в `config/default.ini` и может быть переопределён пользователем:

```ini
ai.cloud_provider = openai-compatible
ai.cloud_base_url = https://{WorkspaceId}.ap-southeast-1.maas.aliyuncs.com/compatible-mode/v1
ai.cloud_model = qwen4-max
ai.allow_cloud_fallback = false
```

Desktop получает ключ только из `AUTOMINDAI_API_KEY`. Облачный fallback оставлен выключенным, пока пользователь явно его не разрешит. Существующие пользовательские настройки не перезаписываются новым `default.ini`.

Android отправляет system/user messages на `/chat/completions`, принимает текстовый `message.content` и text parts в массиве content. Desktop C++ адаптер также принимает строки и typed text parts, игнорируя изображения/аудио/прочие payload части. Клиенты используют non-streaming requests, поэтому совместимый сервер должен принимать обычный Chat Completions request с `model`, `messages`, `temperature`, `max_tokens` и `Authorization: Bearer ...`. Документация Model Studio от 31.12.2026 также рекомендует Responses API для новых agent/tool workflows; AutoMindAI пока сохраняет Chat Completions как совместимый мост с существующими Android/Qt-клиентами. Переход на Responses API и использование встроенных инструментов — отдельная интеграция, а не неявное обещание текущего клиента.

Текущий Android UI посылает текстовый запрос. Он **пока не передаёт изображения/видео**, не исполняет `tool_calls`/function calling и не использует Qwen4 multimodal processor/vision projector. При ответе с tool calls приложение возвращает явное сообщение о том, что инструментальный цикл ещё не подключён, вместо того чтобы молча показать пустой ответ. Полноценная multimodal и tool compatibility остаются отдельными этапами интеграции.

Для Android локальный HTTP разрешён только на `127.0.0.1`/`localhost`; облачный endpoint обязан быть HTTPS. Workspace ID и cloud base URL хранятся как настройки; API key — только в Android Keystore. На desktop следует использовать OS credential store, на сервере — secret manager/environment injection, не коммитить ключи в репозиторий.

## Проверки и незакрытые условия

- Модель ID, построение Singapore endpoint и URL policy покрыты unit tests.
- Локальная Qwen3 integrity/download policy не изменена.
- Реальный Qwen4 запрос требует пользовательского Workspace ID и API key; в исходниках и тестах нет настоящих credentials.
- Локальная установка и inference Qwen4 на текущем сервере не заявлены.
- Для обработки изображений/видео, tool calling, streaming и end-to-end подключений Qt/UE5/DevAgent нужны отдельные проверенные адаптеры.
