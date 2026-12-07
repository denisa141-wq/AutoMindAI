# AI chat setup

The Qt desktop application includes an AI text-chat screen backed by the existing conversation engine and an OpenAI-compatible Chat Completions provider.

## Configuration

In `config/default.ini`, configure the provider endpoint and model:

```ini
ai.base_url = https://api.openai.com/v1
ai.model = gpt-4o-mini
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

The application loads local memory and knowledge stores from its configured data directory when available. Chat history is saved as JSON in the user's writable Qt application-data directory (`AppDataLocation/data/chat_history.json`). It is restored on the next launch and limited to the latest 40 user/assistant messages. The file is stored locally in readable (unencrypted) form; protect the operating-system account and device accordingly. Clearing chat removes the saved history file.

## Scope and limitations

- This is text chat, not a vehicle diagnostic session.
- It does not implement OEM diagnostic protocols, ECU coding, calibration editing, flash/EEPROM read/write, or immobilizer functions.
- Do not use it to program an ECU. ECU programming requires a separate implementation with ECU identity checks, verified backups, stable power checks, explicit confirmation, and recovery procedures.
- TLS certificate verification remains enabled by the HTTPS transport.
