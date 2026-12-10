# Android runtime profile adapter

Android hardware telemetry is now mapped into the same field semantics as the
shared C++ `HardwareSnapshot` and evaluated by an Android Kotlin port of
`select_runtime_profile()` in `src/runtime/hardware_profile.cpp`.

## Mapping

- CPU cores and total/available RAM map directly to the shared snapshot.
- Android GLES 3+ capability maps to graphics presentation availability only.
- GPU compute remains false until a real inference backend is initialized and
  validated. Android dedicated and available VRAM are not guessed.
- Battery saver, power-source known state and on-battery state are preserved.
- Android thermal categories map to the shared Unknown/Normal/Warm/Hot/Critical
  categories.

## Policy behavior

The adapter mirrors the C++ tier thresholds and policy outputs. Minimal devices
use a 2D avatar, one task slot and no local-model memory budget. Balanced devices
may use 3D presentation when GLES 3+ is advertised, but retain cloud-preferred
inference and a conservative two-task policy. Battery saver, on-battery state
and thermal pressure reduce animation and keep heavy background work disabled.
The High tier remains unreachable with the current Android collector because
GPU compute and dedicated VRAM are intentionally unvalidated.

## Boundary

This is an Android-side policy adapter, not JNI and not a native C++ runtime
link. The Android Gradle application currently builds independently of the
root Qt/CMake desktop target. The adapter keeps the policy semantics aligned
and exposes a typed profile for Android UI/runtime decisions. A future native
bridge can replace this Kotlin port once the Android app links the shared C++
core.

## Tests

Unit tests cover snapshot mapping, balanced and minimal profiles, power/thermal
degradation, and fail-closed handling of unknown power telemetry. CI executes
these tests before the Android API 26 build.
