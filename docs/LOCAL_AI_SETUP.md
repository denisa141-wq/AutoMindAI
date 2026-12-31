# Local-first AI setup

AutoMindAI uses Ollama as its default local model provider. The desktop chat sends requests to the loopback interface only; the local HTTP transport does not use a system proxy.

## First launch

1. Install Ollama for Windows.
2. Open PowerShell and download the default model:

   `ollama pull qwen2.5:7b`

3. Ensure the Ollama service is running. The default OpenAI-compatible endpoint is `http://127.0.0.1:11434/v1`.
4. Start AutoMindAI and open **AI чат**. The first request checks whether the local endpoint and model are available.

The model can be changed in `config/default.ini`:

```ini
ai.local_base_url = http://127.0.0.1:11434/v1
ai.local_model = qwen2.5:7b
```

Only HTTP loopback endpoints are accepted for keyless local inference. Non-loopback endpoints must use HTTPS and a configured API key.

## Optional cloud fallback

Cloud fallback is disabled by default. To make it available, set `AUTOMINDAI_API_KEY` for the OpenAI-compatible provider or `ANTHROPIC_API_KEY` for Anthropic in the process environment, restart AutoMindAI, then enable **Настройки → Разрешить облачный резерв**. When enabled, the conversation may be sent to the selected provider after local failure, Severe/Critical resource pressure, or an insufficient verified memory budget for local ONNX inference.

When enabled, local inference remains primary. If the local provider fails, the current request and conversation context may be sent to the configured cloud provider. Turning the switch off restores local-only behavior. API keys are not stored in the INI file.

Default new-install cloud settings use Qwen4 through Model Studio (Singapore). Replace the workspace placeholder and use a key created in the same region:

```ini
ai.cloud_base_url = https://{WorkspaceId}.ap-southeast-1.maas.aliyuncs.com/compatible-mode/v1
ai.cloud_model = qwen4-max
ai.allow_cloud_fallback = false
```

The key is still supplied as `AUTOMINDAI_API_KEY`, not stored in `default.ini`. Existing user configs are preserved. Qwen4 is not installed into the Android APK; Android keeps its separate Qwen3 0.6B offline fallback.

## Privacy and diagnostics

- Local requests use HTTP only to `127.0.0.1`, `localhost`, or `::1`.
- Local requests bypass system proxies.
- Remote HTTP endpoints are rejected.
- The application does not silently enable cloud fallback.
- If Ollama is stopped or the selected model is missing, the chat reports the provider error. Install or start the local model, or explicitly enable cloud fallback if desired.
