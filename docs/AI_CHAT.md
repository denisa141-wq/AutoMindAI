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

The cloud provider is optional. Configure its endpoint and model in `config/default.ini`:

```ini
ai.cloud_base_url = https://api.openai.com/v1
ai.cloud_model = gpt-4o-mini
ai.allow_cloud_fallback = false
```

Set the API key in the environment of the process that launches AutoMindAI. Do not put the key in the INI file or commit it to source control.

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

Cloud fallback is disabled by default. It can only be enabled when the cloud API key is available and the user explicitly enables the setting. Enabling fallback permits conversation context to be sent to the configured cloud endpoint if the local provider fails.

## Conversation and memory

Chat history is saved as JSON in the user's writable Qt application-data directory (`AppDataLocation/data/chat_history.json`). It is restored on the next launch and limited to the latest 40 user/assistant messages. The file is stored locally in readable (unencrypted) form; protect the operating-system account and device accordingly. Clearing chat removes the saved history file.

Memory and knowledge stores are also local. Personal memory writes and deletes require explicit user approval; extracted memory candidates remain pending until reviewed.

## Scope and limitations

- This is text chat, not a live vehicle diagnostic session.
- It does not implement OEM diagnostic protocols, ECU coding, calibration editing, flash/EEPROM read/write, or immobilizer functions.
- Do not use it to program an ECU. ECU programming requires a separate implementation with ECU identity checks, verified backups, stable power checks, explicit confirmation, and recovery procedures.
- TLS certificate verification remains enabled for HTTPS transport.
- Voice input/output is an optional local subsystem: push-to-talk Faster-Whisper recognition, Canora/Piper/Qwen3 synthesis adapters, and an optional MFA-to-viseme bridge are implemented in source. They require separately installed model assets, a supported microphone/audio device, and optional Qt Multimedia. Real-audio quality and end-to-end MetaHuman animation still require validation on target hardware; see [VOICE_ENGINE.md](VOICE_ENGINE.md).
