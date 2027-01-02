# AutoMindAI

AutoMindAI is a cross-platform C++20 application foundation for an AI-assisted automotive diagnostics and ECU-engineering platform. The repository is the canonical source tree; historical ZIP archives are retained as reference material and are not required to build the current source.

## Current source milestone: 0.28.0

The current tree contains:

- Portable C++20 core, CLI, configuration and module/plugin infrastructure.
- Qt Quick desktop shell with persisted assistant profile settings, an integrated AI text-chat screen and a collapsible right-side AI-agent dock for quick commands.
- OpenAI-compatible chat requests through the Qt HTTPS transport, with API credentials read from `AUTOMINDAI_API_KEY`.
- Chat context enriched from the local memory and knowledge stores.
- Standard OBD-II DTC decoding and a documented subset of Mode 01 PIDs.
- ELM327 response parsing and a serial byte-channel client for Windows COM and POSIX TTY devices.
- Provider-neutral conversation orchestration with automatic diagnostics/programming/social mode routing, an OpenAI-compatible chat-completions provider, local memory/knowledge storage, retrieval and controlled-learning components.
- An optional Qt HTTPS transport adapter for desktop builds when Qt Network is installed.
- A platform-neutral avatar presentation controller with render modes, activity states, asset URI handling and guarded lip-sync level input.
- A provider-neutral C++20 voice synthesis contract with validated PCM output, a Qt Canora ONNX adapter, Windows/local audio playback when Qt Multimedia is available, waveform-amplitude mouth feedback, and an optional Russian Montreal Forced Aligner (MFA) path that converts IPA phone intervals into bounded viseme events.
- Multi-agent orchestration foundation with eight role definitions, deterministic task planning, thread-safe registry and fail-closed dispatch. The first built-in Diagnostics specialist performs local read-only decoding of explicitly supplied raw SAE DTC bytes; it does not connect to a vehicle.
- An encrypted backup/recovery workflow with Windows DPAPI key protection, chunked AES-256-GCM V3 snapshots, HMAC-SHA-256 manifests, authenticated restore, V2 compatibility, verified retention pruning, allowlisted change monitoring and a desktop recovery page. Cross-device key export/rotation and crash/power-loss validation remain pending.

## Primary project platform

Android is the temporary primary user-facing home and control surface for AutoMindAI. Desktop Qt, UE5.6 avatar rendering and DevAgent remain connected companion/backend components; this is an Android-first transition, not an Android-only rewrite. See [Android primary-home architecture](docs/ANDROID_PRIMARY_HOME_ARCHITECTURE_RU.md) for boundaries, integration stages and verification criteria. Cross-installation communication, peer-to-peer fallback when DevAgent is unavailable, pairing, synchronization and federation security are specified in [Device Federation Architecture](docs/DEVICE_FEDERATION_ARCHITECTURE_RU.md).

## Hardware-aware runtime foundation

The runtime is split into three stages:

1. **Inventory:** Windows APIs report logical CPU count, physical/available RAM, display-adapter presence and dedicated video memory.
2. **Monitoring:** a persistent platform monitor samples CPU utilization between calls, reports system-volume free/total capacity and power-source state. CPU utilization is intentionally unknown on the first sample; unsupported sensor values remain unknown.
3. **Adaptation:** a deterministic policy selects Minimal/Balanced/High profiles and limits background work when CPU load, free disk space, power or thermal state requires it. GPU display capability is not treated as proof of AI compute; GPU inference is enabled only after a backend adapter initializes and passes its self-test.

The current Windows collector does **not** claim SMART drive-health, CPU/GPU temperature or fan-speed telemetry. Those require separately validated providers and remain unknown rather than being guessed. The monitor is read-only: it does not change Windows power plans, drivers, BIOS settings or thermal limits.

## Build

Core requirements:
- CMake 3.20+
- C++20 compiler (GCC 10+, Clang 12+, or current MSVC)

Optional desktop requirements:
- Qt 6.2+ Core, Gui, Qml, Quick, QuickControls2
- Qt 6.2+ Network to build the Qt HTTPS transport adapter

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
```

For Windows/MSVC setup, see [Russian build guide](docs/BUILD_RU.md). The portable core can be built without Qt when CMake detects no Qt installation; this does not build the GUI.

When the Qt Quick components are available, CMake creates `automindai_gui`. When Qt Network is available, it also creates `automind_qt_transport`.

### Optional standalone DevAgent service

The complete C++20 DevAgent source, tests, Linux installer and systemd unit are included under `devagent/`. It remains a separate process with its own scheduler, durable state, resource governor, runtime control socket and restricted build/test engine; it is not loaded into the AutoMindAI process. The default is OFF so Android and lightweight application builds do not acquire server dependencies. On a supported Linux/desktop host with SQLite development files installed, enable it explicitly:

```bash
cmake -S . -B build-devagent -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=ON -DAUTOMINDAI_BUILD_DEVAGENT=ON \
  -DAUTOMINDAI_BUILD_TESTS=ON
cmake --build build-devagent --parallel 1
ctest --test-dir build-devagent --output-on-failure --parallel 1
```

This builds the `automindai-devagent` executable and registers its tests with the parent CTest run. Building the source does not install or replace the systemd service. Use `devagent/deploy/install.sh` only after a clean build/test and an explicit deployment review.

## Tests and verification

Use the maintained suite entry points in [Testing and verification](docs/TESTING.md). The root `python -m pytest -q` command excludes historical snapshots, vendored test trees, and runtime tests that require Blender. Memory Gateway and Speech Gateway tests must be run from their own service directories.

## What is implemented and what is not

Implemented source components are not automatically wired into every application screen. The Qt desktop GUI now includes an AI text-chat screen connected to the conversation engine. Vehicle diagnostics, ECU engineering and knowledge-management workflows remain incomplete.

Vehicle support currently stops at the documented OBD-II/ELM327 foundation. The following are not implemented as production-ready vehicle functions:

- Standalone receive-side ISO-TP classic-CAN multi-frame reassembly is implemented and tested, but is not yet integrated with a physical CAN/J2534 adapter or an outgoing flow-control/transport path; K-line and J2534/raw CAN hardware interfaces remain unimplemented.
- OEM diagnostic sessions, manufacturer-specific DTC databases and live-data scaling.
- ECU identification/capability discovery, actuator tests, DTC clearing, coding or adaptation.
- Flash/EEPROM read/write, ECU programming and immobilizer operations.

The AI chat uses a local Ollama model by default and does not require a cloud API key for local inference. Optional cloud fallback is disabled by default and requires explicit user enablement plus the selected provider key (`AUTOMINDAI_API_KEY` for OpenAI-compatible endpoints or `ANTHROPIC_API_KEY` for Anthropic). When enabled, conversation history and the current request may be sent to that provider after local failure, Severe/Critical resource pressure, or an insufficient verified memory budget for local ONNX inference; do not commit secrets. Local and cloud endpoints/models are configured separately in `config/default.ini`. Local memory storage does not itself imply automatic learning or model-weight training. See [AI chat setup](docs/AI_CHAT.md) and [local AI setup](docs/LOCAL_AI_SETUP.md).

Voice synthesis has a Canora ONNX worker and Qt process adapter. When Qt Multimedia is available, assistant responses are synthesized off the GUI thread, played through the default audio device, and drive bounded waveform-amplitude mouth movement. An optional local Russian Montreal Forced Aligner (MFA) integration can align the generated Canora WAV against its transcript and pass IPA phone intervals into the C++ viseme timeline; when MFA is absent or alignment is invalid, playback falls back to approximate text-timed mouth movement. The repository tests validate parsing, bounds, fallback behavior and a mocked MFA invocation, but they do not prove that the Russian models download correctly or that real speech aligns accurately on a target machine. Real Canora/MFA audio validation remains outstanding. A Piper CLI fallback and push-to-talk local speech recognition through Faster-Whisper are implemented as optional components; they require separately installed models and a supported microphone. See [VOICE_ENGINE.md](docs/VOICE_ENGINE.md) for setup and limitations. 3D rendering remains a preview foundation. The avatar presentation-state controller and its unit tests are present. The desktop dashboard can load an optional Qt Quick 3D geometric preview when Qt Quick 3D is installed, with a 2D fallback; this is not yet a production rigged character or a validated end-to-end MetaHuman lip-sync pipeline. The first avatar's visual direction and integration requirements are documented in [AVATAR_DESIGN.md](docs/AVATAR_DESIGN.md). The supplied portrait is a 2D reference, not a rigged 3D asset. Native plugins run in-process and are not a security sandbox; load only trusted plugins.

## Dependency installation

The cross-platform dependency installation contract and initial official-source catalog are documented in [Dependency Installer](docs/DEPENDENCY_INSTALLER.md). The current increment validates catalog security defaults in CI; it does not yet install or update packages. No dependency desktop shortcuts or third-party startup entries are permitted.

## Repository maintenance

Historical archives and legacy snapshots are retained for reference. `tools/cleanup_repo.sh` defaults to a dry run. It only stages historical material for removal when explicitly invoked with `--apply`; review the staged changes and run CI before committing. The root `ПРОЧИТАТЬ_ПЕРЕД_ПРОВЕРКОЙ.txt` is preserved.

## Safety

Do not use the current build to write to an ECU or alter vehicle calibrations. Future programming workflows must include ECU identification, compatibility checks, verified backups, power-stability checks, explicit user confirmation and recovery procedures. AI-generated calibration changes must never be applied automatically.

See [the multi-agent architecture](docs/agents.md), `docs/AUDIT_0.26.1.md`, `docs/ARCHITECTURE.md`, `docs/AI_CORE.md` and `docs/OBD2_FOUNDATION.md` for detailed status and limitations.


## Secure backup transfer and SMART inventory

The optional Python utility in `tools/backup/` encrypts backup files with AES-256-GCM and PBKDF2-HMAC-SHA256. It supports authenticated decryption and verified passphrase rotation through a temporary file followed by atomic replacement. Install its dependency with `python -m pip install -r tools/backup/requirements.txt`. The passphrase is entered interactively and is not stored by the utility.

The Windows read-only disk inventory script is `tools/hardware/check-smart.ps1`. It queries Windows physical-disk reliability counters and optionally records the smartmontools adapter scan. Missing counters are reported as unavailable, not as a healthy result. Physical SATA/NVMe validation is still required.

These utilities are not yet integrated into the application's automatic backup scheduler or cross-device key-management UI.

### Federated device network

The shared Device Gateway v1 contract and capability allowlist live in `protocol/device_gateway/v1/`. Android is the temporary primary home and includes a WSS client with orchestrator → trusted direct peer → relay failover. The C++ core contains message validation and route selection policy. The Device Gateway relay, RFC 7662 OAuth 2.0 token-introspection adapter and SQLite-backed anti-replay state are implemented. Production rollout still requires a configured external pairing/identity issuer, TLS certificate/key, Android durable outbox, desktop clients, end-to-end encryption and multi-install integration tests. See `docs/DEVICE_FEDERATION_ARCHITECTURE_RU.md` for the verified implementation boundary.

Device Gateway deployment and identity-provider requirements: `docs/DEVICE_GATEWAY_DEPLOYMENT_RU.md`. The service intentionally refuses startup without a production token verifier and TLS keypair.

- Integration source reconciliation: `docs/INTEGRATION_SOURCE_MATRIX_RU.md` and `STAGE44_SOURCE_RECONCILIATION_REPORT_RU.md`.
