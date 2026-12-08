# AutoMindAI

AutoMindAI is a cross-platform C++20 application foundation for an AI-assisted automotive diagnostics and ECU-engineering platform. The current working branch is `codex/automindai-fix`; it is maintained separately from the newer `main` branch.

## Current source milestone: 0.26.1

The repository root is the active source tree. The project includes a portable C++20 core, CLI, configuration and module/plugin infrastructure, AI conversation and local-knowledge components, automatic interaction-mode routing (automotive diagnostics, programming, and social conversation), manual mode override, assistant profile persistence, OBD-II decoding, an ELM327 response parser, and a cross-platform serial byte channel/client.

The optional Qt Quick desktop target currently provides the profile-oriented UI. It is not the newer AI-chat/avatar desktop application available on `main`. Do not assume that features present on `main` are already integrated into this branch.

## Build

Requirements for the core:
- CMake 3.20 or newer
- C++20 compiler (GCC 10+, Clang 12+, or current MSVC)

Optional requirements for the desktop GUI:
- Qt 6.2 or newer: Core, Gui, Qml, Quick, QuickControls2

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

When Qt 6 is detected, CMake also creates `automindai_gui`. Without Qt, the portable core and CLI still build and test normally.

## Current limitations

- Serial transport supports USB serial and Bluetooth Classic SPP only when the operating system exposes the adapter as a COM port or tty device. Direct Bluetooth Low Energy GATT and Wi-Fi socket transports are not implemented. A real adapter/vehicle test is still required.
- ISO-TP multi-frame transport, K-line, J2534, and raw CAN hardware interfaces are not integrated in this branch.
- No code clearing, actuator tests, ECU programming, Flash/EEPROM read/write, or immobilizer operations are implemented.
- PID support is limited to the implemented standard subset. Manufacturer-specific DTC descriptions, live-data scaling, and diagnostic sessions are not implemented.
- The GUI is optional. Its compilation and runtime must be verified in a Qt-enabled build; a core-only build does not verify the GUI.
- Voice capture, STT/TTS, a production rigged 3D avatar, and audio-driven lip synchronization are not implemented in this branch.
- The AI components provide application-level conversation/knowledge functionality; they do not train model weights autonomously.
- Native plugins execute in-process and are not sandboxed. Load only trusted, reviewed plugins.

## Multi-agent foundation

A provider-neutral agent registry and deterministic task router are available as a foundation. The specialist agents are not yet implemented or connected to the UI; missing handlers fail explicitly. See `docs/agents.md`.

## Documentation

See:
- `docs/AI_CORE.md`
- `docs/AI_MEMORY.md`
- `docs/ARCHITECTURE.md`
- `docs/ASSISTANT_PROFILE.md`
- `docs/DESKTOP_UI.md`
- `docs/OBD2_FOUNDATION.md`

## Branch integration policy

The working branch is maintained separately from `main`. Changes from `main` or feature branches must be ported selectively, reviewed for dependencies and conflicts, and tested before integration. Do not merge the entire divergent `main` history into this branch as a shortcut.
