# Adaptive resource governor

The resource governor adds a deterministic, stateful policy layer over
`HardwareSnapshot` and `select_runtime_profile()`.

## Behavior

- Moderate pressure reduces animation rate, caps parallel work at two tasks,
  and pauses heavy background work.
- Severe pressure switches to the minimal profile, disables local-model memory
  allocation, and limits work to one task.
- Critical thermal or memory pressure immediately disables 3D rendering, falls
  back to the lightweight 2D presentation, and retains the minimal profile.
- Degradation is debounced (two consecutive samples by default); recovery
  requires four consecutive healthy samples. Critical pressure is immediate.
- Unknown telemetry is not treated as a measured zero. Existing conservative
  profile selection still applies when core inventory is unknown.

## Safety boundary

This module only returns a policy decision. It does not change Windows power
plans, CPU/GPU clocks, process priority, drivers, cooling controls, or files.
It does not claim that GPU inference is available: only a separately validated
inference backend may set `gpu_compute_available`.

The Windows collector reports CPU count, system RAM, power source, battery-saver
state, DXGI adapter inventory and available local video-memory budget. Thermal
state and GPU compute remain unknown until their platform/runtime probes are
implemented and validated. The Qt avatar bridge now consumes the governor
output and exposes resource pressure to the UI. Android telemetry is not yet
bridged into the shared C++ snapshot.

## Validation

Portable unit tests cover pressure classification, debounce, recovery,
critical override, low-memory behavior and unknown telemetry. Device-specific
thermal/GPU telemetry and real DirectML inference require separate validation
on target hardware.
