# AutoMindAI

AutoMindAI is a modular automotive diagnostics and ECU engineering platform under active development.

## Current milestone: 0.9.0 — ELM327 response decoding foundation

This milestone adds an ELM327 text-response parser on top of the transport-independent OBD-II decoder. It handles compact and spaced hexadecimal replies, optional 11-bit/29-bit CAN headers, DLC removal, common adapter error messages, and decoding of positive Mode 01 and Mode 03 replies. The Qt Quick desktop UI remains an optional target.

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

- ELM327 response text parsing is implemented, but no physical serial/Bluetooth/Wi-Fi transport is connected. CAN transport, ISO-TP multi-frame reassembly, K-line, J2534, and adapter command sequencing are not implemented.
- No code clearing, actuator tests, ECU programming, Flash/EEPROM write, or immobilizer operations are implemented.
- PID support is intentionally limited to a documented standard subset. ECU support must be queried before requesting a PID.
- Manufacturer-specific DTC descriptions, live-data scaling, and diagnostic sessions are not implemented.
- The GUI remains an optional Qt Quick front end. Qt 6 is not installed in the current Linux build environment, so GUI compilation/runtime is not verified here.
- Voice/TTS/STT, rendered 3D avatars, and lip synchronization are not connected. Profile preferences are persisted only.
- Native plugins execute in-process and are not sandboxed. Load only trusted, reviewed plugins.

See `docs/ARCHITECTURE.md`, `docs/ASSISTANT_PROFILE.md`, `docs/DESKTOP_UI.md`, and `docs/OBD2_FOUNDATION.md`.
