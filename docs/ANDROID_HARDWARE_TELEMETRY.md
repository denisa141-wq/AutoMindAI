# Android hardware telemetry contract

The Android collector now exposes a versioned telemetry payload through
`AndroidHardwareSnapshot.toTelemetryJson()`.

## Contract

- `schema_version` is currently `1`.
- `platform` is `android`.
- `collected_at_epoch_ms` is the collection timestamp supplied by the caller
  or the current device clock.
- Hardware measurements live under `hardware` and use snake_case names.
- A measurement that Android cannot report is serialized as JSON `null`,
  not as a fabricated zero or false value.
- GPU compute is explicitly false until a supported inference backend has
  actually been validated. GLES support does not imply GPU inference support.
- Dedicated GPU memory remains null because the Android collector does not
  currently expose a reliable device-wide VRAM budget.
- Thermal state is null on Android versions or devices where the thermal API
  does not provide a recognized state.

## Compatibility and boundaries

The payload is an export contract, not a live synchronization channel. It does
not open network connections, upload device data, or grant remote control.
A future transport layer must require explicit pairing, authentication, user
consent, integrity verification, and replay protection before transmitting it.

The schema is intentionally versioned so a future desktop/Android adapter can
map it into the shared C++ `HardwareSnapshot` without assuming that Android
GLES capability is equivalent to a validated DirectML/CUDA/Vulkan compute
backend.

## Validation

The Android unit tests verify schema versioning, stable field names, known
measurements, and null handling for unknown power and thermal measurements.
CI runs these tests before assembling the API 26-compatible application.
