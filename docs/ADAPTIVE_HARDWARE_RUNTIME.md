# AutoMindAI adaptive hardware runtime

## Objective

AutoMindAI must adapt its workload to the actual capabilities and current operating conditions of each Windows PC, Android phone or tablet. A single fixed graphics/model configuration is not acceptable. Diagnostics, data safety and synchronization take priority over avatar quality and optional local AI workloads.

## Capability discovery

Platform-specific collectors produce a HardwareSnapshot containing:
- logical CPU core count;
- total and currently available RAM;
- dedicated GPU memory when the operating system exposes it;
- whether a supported GPU compute backend is available (not merely whether a GPU exists);
- battery-saver state and whether the device is on battery;
- thermal state when the operating system exposes a reliable signal.

Unknown values remain unknown. A missing sensor, permission or driver must not be interpreted as unlimited capacity. The portable C++ policy consumes a snapshot and selects a RuntimeProfile; it does not probe hardware itself or change operating-system settings.

## Runtime modes

### Minimal
- 2D avatar/status presentation; no mandatory 3D renderer.
- Cloud-preferred inference; do not allocate memory for a local model by default.
- One heavy task at a time.
- Disable heavy background work.
- Preserve diagnostics, local storage, sync and safety-critical notifications.

### Balanced
- 3D avatar only when a supported GPU compute/graphics capability is detected; otherwise use 2D.
- Hybrid inference when acceleration is available; otherwise cloud-preferred.
- Limit parallel heavy tasks and local model memory.
- Keep optional heavy background jobs paused.

### High
- 3D avatar and local-preferred inference only when CPU, RAM, available memory and GPU thresholds are satisfied.
- Bound parallel tasks and local model memory; never allocate all available RAM/VRAM.
- Permit heavy background work only when not on battery saver and not thermally constrained.

The initial portable policy uses conservative baseline thresholds. They are starting defaults, not claims that a given device will sustain a specific frame rate or model. They must be tuned from measured telemetry and user-selected limits.

## Dynamic adaptation

Re-evaluate the profile when:
- available memory changes materially or the OS reports memory pressure;
- battery saver is enabled/disabled or power source changes;
- thermal state becomes warm/hot/critical;
- GPU backend initialization fails;
- the user changes performance, data or battery preferences.

On thermal or power pressure, reduce avatar frame rate and animation, pause nonessential background inference/training, reduce concurrency and release optional caches. Never kill or delay an active diagnostic transaction or corrupt an in-progress file write. If GPU initialization fails, fall back to CPU/cloud and 2D presentation.

## Safety and user control

- Never overclock, undervolt, change fan curves, modify drivers or alter OS power plans automatically.
- Never disable thermal protections or platform battery protections.
- Do not silently download large local models. Show storage/RAM requirements and request user approval.
- The user can choose Battery saving, Balanced or Performance mode; automatic mode is the default and respects OS power/thermal signals.
- Hardware inventory stays local by default. Share only coarse capability information when needed for support and only with consent.
- Adaptation must not reduce diagnostic data integrity, ECU read/write verification, backup behavior or security checks.

## Platform implementation

- Windows: query CPU/RAM through supported OS APIs; detect GPU/VRAM and compute backends through their respective vendor/runtime APIs. Handle hybrid graphics and missing drivers.
- Android 8.0/API 26+: use API-26-compatible system services and runtime checks for newer thermal/performance APIs. Use ActivityManager memory information, supported hardware feature/graphics capability checks, battery/power broadcasts and supported thermal signals when available. Android background execution limits still apply.
- Shared C++20 layer: deterministic policy maps HardwareSnapshot to RuntimeProfile. Native collectors remain platform-specific and must not leak Android/Windows APIs into the portable core.
- Unreal/3D: quality levels, render scale, effects and animation rate are selected from the runtime profile. A 2D fallback remains available.
- AI inference: select among cloud, CPU and GPU backends only after verifying that the backend is actually installed and initialized. The presence of CUDA/Vulkan/DirectX hardware alone is not proof that a model can run.

## Initial code status

The portable C++ runtime policy and unit tests are an initial deterministic foundation. Hardware collection adapters, live monitoring, actual renderer quality switching, inference backend discovery and Android UI integration are not yet implemented. Those require platform-specific code and device/emulator validation.

## Acceptance tests

- Unknown/incomplete hardware data selects a safe non-accelerated fallback.
- Low RAM or low CPU selects Minimal mode.
- A capable device can select High mode without consuming all available RAM.
- Battery saver and thermal pressure stop heavy background work and reduce animation.
- GPU backend initialization failure falls back without crashing diagnostics.
- Profile changes do not interrupt an active diagnostic operation or partially committed file.
- API-26 Android device runs core diagnostics/sync with the 2D fallback.
- Windows integrated-GPU and discrete-GPU configurations are both tested.
