# AutoMindAI — Core Bootstrap 0.2.0

C++20 foundation for the AutoMindAI Windows application.

## Implemented
- Application entry point and timestamped logger.
- `Result<T>` / `Result<void>` and structured `Error` codes.
- INI-style `key=value` configuration loader with malformed-line and duplicate-key checks.
- Module interface and registry with deterministic startup/shutdown and rollback of started modules when initialization fails.
- CMake build and CTest test target.

## Build
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

## Current boundaries
This is a foundation, not a finished diagnostic product. It does not yet communicate with vehicles, read/write ECU memories, perform immobilizer operations, or modify its own executable code. Hardware communication and ECU write operations must be implemented later behind explicit, testable interfaces and safety checks.
