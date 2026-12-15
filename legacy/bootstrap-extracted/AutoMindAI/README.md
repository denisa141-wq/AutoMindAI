# AutoMindAI

Initial C++20 core skeleton for the Windows automotive diagnostics and ECU engineering platform.

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build --output-on-failure
```

## Initial architecture

- `src/core`: application lifecycle and core services
- `src/common`: shared infrastructure such as logging
- `src/diagnostics`: vehicle diagnostics (planned)
- `src/ecu`: ECU/Flash/EEPROM workflows (planned)
- `src/ai`: AI orchestration and controlled learning (planned)
- `src/voice`: speech and avatar subsystem (planned)
- `src/interface`: desktop UI (planned)
- `src/database`: persistent knowledge base (planned)
- `tests`: automated tests

No vehicle communication, ECU writing, immobilizer operations, or self-modifying code is implemented in this bootstrap.
