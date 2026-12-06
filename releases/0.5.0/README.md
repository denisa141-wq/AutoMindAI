# AutoMindAI

AutoMindAI is a modular automotive diagnostics and ECU engineering platform under active development.

## Current core version: 0.5.0

The 0.5.0 milestone adds runtime loading of native plugin libraries through a versioned C ABI, optional plugin auto-loading from configuration, and a small command-line shell for help, version, and configuration validation. The core retains dependency-aware startup and reverse-order shutdown.

## Build

Requirements:
- CMake 3.20 or newer
- A C++20 compiler (GCC 10+, Clang 12+, or a current MSVC toolset)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Run from the project directory:

```bash
./build/automindai
./build/automindai --help
./build/automindai --version
./build/automindai --check-config --config config/default.ini
```

A configuration file can also be supplied as the first positional argument for backward compatibility.

## Runtime plugins

Set `modules.autoload = true` and `modules.directory = modules` in `config/default.ini` to load native plugin libraries at startup. Auto-loading is disabled by default.

A plugin must export `automindai_get_plugin_api_v1` and provide `AutomindaiPluginApiV1` from `src/plugins/plugin_api.h`. The interface uses only C-compatible values and opaque instance pointers; it does not transfer STL objects or C++ ownership across the boundary. Plugin ABI version 1 is required.

**Security note:** a native plugin executes with the same operating-system permissions as AutoMindAI. Only load plugins from trusted, reviewed sources. Dynamic loading is not a sandbox. Keep auto-loading disabled unless the plugin directory is controlled.

## Module lifecycle

Modules expose a stable ID, optional dependency IDs, initialization, and shutdown. The registry checks missing dependencies and cycles before startup, initializes in dependency order, and shuts down in reverse order. A module whose own initialization returns failure must clean up any resources it acquired before returning.

## Current limitations

- The command-line shell is an initial control surface, not the planned graphical desktop interface.
- No real vehicle communication, ECU read/write, voice, or AI learning subsystem is connected yet.
- Plugin loading is native in-process loading, not process isolation.
- Builds and tests in this milestone are verified on Linux/GCC. Windows/MSVC still requires a separate build verification.

See `docs/ARCHITECTURE.md` and `docs/CHANGELOG.md`.
