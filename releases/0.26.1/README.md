# AutoMindAI

AutoMindAI is being developed as a universal AI platform first. Automotive diagnostics and ECU engineering will be added later as a separate specialization.

## Current milestone: 0.11.0 — provider-neutral AI conversation core

This milestone adds a cross-platform serial byte channel and an ELM327 command client. It supports USB serial adapters and Bluetooth Classic SPP adapters exposed by the operating system as a COM/tty serial port, initializes the adapter, sends Mode 01/03 requests, applies command timeouts and bounded retries, and decodes responses through the existing parser. A transport failure puts the command stream into a fail-closed desynchronized state; create a new client after reopening the serial port before issuing further commands. The Qt Quick desktop UI remains an optional target.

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
- ISO-TP multi-frame reassembly, K-line, J2534, and CAN hardware interfaces are not implemented.
- No code clearing, actuator tests, ECU programming, Flash/EEPROM write, or immobilizer operations are implemented.
- PID support is intentionally limited to a documented standard subset. ECU support must be queried before requesting a PID.
- Manufacturer-specific DTC descriptions, live-data scaling, and diagnostic sessions are not implemented.
- The GUI remains an optional Qt Quick front end. Qt 6 is not installed in the current Linux build environment, so GUI compilation/runtime is not verified here.
- Voice/TTS/STT, rendered 3D avatars, and lip synchronization are not connected. Profile preferences are persisted only.
- Native plugins execute in-process and are not sandboxed. Load only trusted, reviewed plugins.

See `docs/AI_CORE.md`, `docs/ARCHITECTURE.md`, `docs/ASSISTANT_PROFILE.md`, `docs/DESKTOP_UI.md`, and `docs/OBD2_FOUNDATION.md`.
