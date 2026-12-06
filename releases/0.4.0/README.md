# AutoMindAI

AutoMindAI is a modular automotive diagnostics and ECU engineering platform under active development.

## Current core version: 0.4.0

The current milestone provides a C++20 application core, INI configuration loading, module lifecycle management, dependency-aware startup ordering, rollback after failed initialization, and automated tests.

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
```

On Windows, run `build\\Release\\automindai.exe` from the project directory so the default relative configuration path resolves. A custom configuration file can be passed as the first argument.

## Module dependencies

Modules implement `automind::modules::IModule`. Each module has a stable ID and may return the IDs of modules it depends on from `dependencies()`. The registry resolves dependencies before initializing any module. It rejects missing dependencies and dependency cycles. Shutdown occurs in reverse initialization order.

## Current limitations

- This milestone has no graphical interface yet.
- No real vehicle communication, ECU read/write, voice, or AI learning subsystem is connected yet.
- Runtime dynamic-library plugin loading is not implemented; modules are currently registered by application code.
- Builds and tests have been run in the current Linux/GCC environment. Windows/MSVC still requires a separate build verification.

See `docs/ARCHITECTURE.md` for the current core design and `docs/CHANGELOG.md` for milestone history.
