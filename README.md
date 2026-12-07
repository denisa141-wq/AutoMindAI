# AutoMindAI

AutoMindAI is a cross-platform C++20 application foundation for an AI-assisted automotive diagnostics and ECU-engineering platform. The repository is the canonical source tree; historical ZIP archives are retained as reference material and are not required to build the current source.

## Current source milestone: 0.26.1

The current tree contains:

- Portable C++20 core, CLI, configuration and module/plugin infrastructure.
- Qt Quick desktop shell with persisted assistant profile settings.
- Standard OBD-II DTC decoding and a documented subset of Mode 01 PIDs.
- ELM327 response parsing and a serial byte-channel client for Windows COM and POSIX TTY devices.
- Provider-neutral conversation orchestration, an OpenAI-compatible chat-completions provider, local memory/knowledge storage, retrieval and controlled-learning components.
- An optional Qt HTTPS transport adapter for desktop builds when Qt Network is installed.

## Build

Core requirements:
- CMake 3.20+
- C++20 compiler (GCC 10+, Clang 12+, or current MSVC)

Optional desktop requirements:
- Qt 6.2+ Core, Gui, Qml, Quick, QuickControls2
- Qt 6.2+ Network to build the Qt HTTPS transport adapter

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

When the Qt Quick components are available, CMake creates `automindai_gui`. When Qt Network is available, it also creates `automind_qt_transport`. The portable core remains buildable without Qt.

## What is implemented and what is not

Implemented source components are not automatically wired into every application screen. In particular, the GUI currently exposes the assistant profile and placeholder navigation pages; it does not yet provide a complete chat, vehicle diagnostics, ECU engineering or knowledge-management workflow.

Vehicle support currently stops at the documented OBD-II/ELM327 foundation. The following are not implemented as production-ready vehicle functions:

- ISO-TP multi-frame transport, K-line and J2534/raw CAN hardware interfaces.
- OEM diagnostic sessions, manufacturer-specific DTC databases and live-data scaling.
- ECU identification/capability discovery, actuator tests, DTC clearing, coding or adaptation.
- Flash/EEPROM read/write, ECU programming and immobilizer operations.

The AI source contains provider and retrieval components, but a working end-user AI session still requires application-level wiring, explicit provider configuration and credentials. API keys must not be committed to the repository. Local memory storage does not itself imply automatic learning or model-weight training.

Voice output/input, 3D avatars and lip synchronization are not connected. Native plugins run in-process and are not a security sandbox; load only trusted plugins.

## Safety

Do not use the current build to write to an ECU or alter vehicle calibrations. Future programming workflows must include ECU identification, compatibility checks, verified backups, power-stability checks, explicit user confirmation and recovery procedures. AI-generated calibration changes must never be applied automatically.

See `docs/AUDIT_0.26.1.md`, `docs/ARCHITECTURE.md`, `docs/AI_CORE.md` and `docs/OBD2_FOUNDATION.md` for detailed status and limitations.
