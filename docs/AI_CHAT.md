# AI chat setup

The Qt desktop application includes a text-chat screen backed by the shared conversation engine, local memory/knowledge stores, and an OpenAI-compatible Chat Completions provider.

## Local-first configuration

The default provider is Ollama on the local machine. Install Ollama, download the configured model, and start its service before sending a chat request.

In `config/default.ini`, configure the local endpoint and model:

```ini
ai.local_base_url = http://127.0.0.1:11434/v1
ai.local_model = qwen2.5:7b
```

The application checks the local model connection when the first request is sent. The initial UI status only confirms that the provider is configured; it does not mean Ollama is running or that the model is loaded.

## Optional cloud provider

The default new-install cloud profile targets Qwen4 through the OpenAI-compatible Chat Completions API. For Alibaba Cloud Model Studio in Singapore, replace `WorkspaceId` with the workspace ID from your account and create the API key in the same `ap-southeast-1` region:

```ini
ai.cloud_provider = openai-compatible
ai.cloud_base_url = https://{WorkspaceId}.ap-southeast-1.maas.aliyuncs.com/compatible-mode/v1
ai.cloud_model = qwen4-max
ai.allow_cloud_fallback = false
```

The API key is read from the environment of the process that launches AutoMindAI as `AUTOMINDAI_API_KEY`. Do not put the key in the INI file or commit it to source control. The default endpoint is a template, not a live endpoint; replace the workspace ID before enabling cloud fallback. Existing per-user INI settings are not overwritten by this new-install default.

Qwen4 is a server/cloud profile. The desktop provider sends standard `model` and `messages` fields to `/chat/completions` and accepts text responses. The current desktop chat does not yet upload image/video content or execute model tool calls. Keep the existing local Ollama/ONNX provider enabled as the local-first path; cloud fallback remains opt-in.

PowerShell:

```powershell
$env:AUTOMINDAI_API_KEY = "YOUR_API_KEY"
.\automindai_gui.exe
```

Linux:

```bash
export AUTOMINDAI_API_KEY="YOUR_API_KEY"
./automindai_gui
```

Cloud fallback is disabled by default. It can only be enabled when the selected cloud provider's API key is available and the user explicitly enables the setting. When enabled, conversation context may be sent to the configured cloud endpoint if the local provider fails, the ResourceGovernor reports Severe/Critical pressure, or a local ONNX model lacks a verified memory budget. A pressured cloud-first turn does not retry the local model.

### Anthropic Claude as an additional provider

Claude is an optional cloud provider; it does not replace the local model or the existing OpenAI-compatible provider. Select it explicitly in `config/default.ini`:

```ini
ai.cloud_provider = anthropic
ai.cloud_base_url = https://api.anthropic.com
ai.cloud_model = claude-sonnet-5
ai.allow_cloud_fallback = false
```

Set `ANTHROPIC_API_KEY` in the environment of the process that launches AutoMindAI. Never place the key in an INI file, source code, logs, or a commit.

PowerShell:

```powershell
$env:ANTHROPIC_API_KEY = "YOUR_ANTHROPIC_API_KEY"
.\automindai_gui.exe
```

Linux:

```bash
export ANTHROPIC_API_KEY="YOUR_ANTHROPIC_API_KEY"
./automindai_gui
```

The Anthropic adapter uses the Messages API directly, sends system instructions separately from user/assistant turns, requires HTTPS, honors cancellation, and limits response bodies to 4 MiB. It extracts only text content blocks. Claude tool execution is not enabled: model output cannot launch commands or modify project files. Cloud fallback remains off until the user explicitly enables it; when enabled, conversation context may leave the device and Anthropic usage is subject to the account's API pricing and data terms.

Return to the existing OpenAI-compatible provider by setting `ai.cloud_provider = openai-compatible` and `AUTOMINDAI_API_KEY`.

## Conversation and memory

Chat history is saved as JSON in the user's writable Qt application-data directory (`AppDataLocation/data/chat_history.json`). It is restored on the next launch and limited to the latest 40 user/assistant messages. The file is stored locally in readable (unencrypted) form; protect the operating-system account and device accordingly. Clearing chat removes the saved history file.

Memory and knowledge stores are also local. Personal memory writes and deletes require explicit user approval; extracted memory candidates remain pending until reviewed.

## Scope and limitations

- This is text chat, not a live vehicle diagnostic session.
- It does not implement OEM diagnostic protocols, ECU coding, calibration editing, flash/EEPROM read/write, or immobilizer functions.
- Do not use it to program an ECU. ECU programming requires a separate implementation with ECU identity checks, verified backups, stable power checks, explicit confirmation, and recovery procedures.
- TLS certificate verification remains enabled for HTTPS transport.
- Voice input/output is an optional local subsystem: push-to-talk Faster-Whisper recognition, Canora/Piper/Qwen3 synthesis adapters, and an optional MFA-to-viseme bridge are implemented in source. They require separately installed model assets, a supported microphone/audio device, and optional Qt Multimedia. Real-audio quality and end-to-end MetaHuman animation still require validation on target hardware; see [VOICE_ENGINE.md](VOICE_ENGINE.md).
