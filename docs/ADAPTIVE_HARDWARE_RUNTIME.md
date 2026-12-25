# AutoMindAI adaptive hardware runtime

## Objective

AutoMindAI adapts its workload to the actual capabilities and current operating conditions of each Windows PC, Android phone or tablet. A single fixed graphics/model configuration is not acceptable. Diagnostics, data safety and synchronization take priority over avatar quality and optional local AI workloads.

## Capability discovery

Platform-specific collectors produce a HardwareSnapshot containing:
- logical CPU core count;
- total and currently available RAM;
- display/graphics adapter availability;
- dedicated GPU memory when the operating system exposes it;
- whether a supported AI GPU-compute backend is installed and initialized;
- battery-saver state and whether the device is on battery;
- thermal state when the operating system exposes a reliable signal.

Graphics presentation and AI compute are independent capabilities. A display adapter or OpenGL/DirectX graphics API can render the 3D avatar without providing a usable AI inference backend. Conversely, an inference backend does not prove that the selected 3D renderer can initialize. The runtime policy must not substitute one capability for the other.

Unknown values remain unknown. A missing sensor, permission or driver must not be interpreted as unlimited capacity. The shared snapshot carries an explicit `power_state_known` flag; an unavailable AC/battery signal is not silently treated as confirmed AC power. The portable C++ policy consumes a snapshot and selects a RuntimeProfile; it does not probe hardware itself or change operating-system settings.

## Runtime modes

### Minimal
- 2D avatar/status presentation; no mandatory 3D renderer.
- Cloud-preferred inference; do not allocate memory for a local model by default.
- One heavy task at a time.
- Disable heavy background work.
- Preserve diagnostics, local storage, sync and safety-critical notifications.

### Balanced
- 3D avatar only when a display graphics capability is reported; otherwise use 2D.
- Keep normal animation rate unless battery-saver, battery-power or thermal pressure is reported.
- Hybrid inference only when a supported GPU-compute backend is verified; otherwise use cloud-preferred inference.
- Limit parallel heavy tasks and local model memory.
- Keep optional heavy background jobs paused.

### High
- Local-preferred inference only when CPU, RAM, available memory and a validated AI compute backend satisfy the policy thresholds.
- Select 3D presentation separately, based on graphics capability.
- Bound parallel tasks and local model memory; never allocate all available RAM/VRAM.
- Permit heavy background work only when power source and battery-saver state are both known safe and the device is not thermally constrained. Unknown power or battery-saver state fails closed and keeps heavy background work paused.

The initial portable policy uses conservative baseline thresholds. They are starting defaults, not claims that a given device will sustain a specific frame rate or model. They must be tuned from measured telemetry and user-selected limits.

## Dynamic adaptation

Re-evaluate the profile when:
- available memory changes materially or the OS reports memory pressure;
- battery saver is enabled/disabled or power source changes;
- thermal state becomes warm/hot/critical;
- graphics or AI backend initialization fails;
- the user changes performance, data or battery preferences.

On thermal or power pressure, reduce avatar frame rate and animation, pause nonessential background inference/training, reduce concurrency and release optional caches. Never kill or delay an active diagnostic transaction or corrupt an in-progress file write. If graphics initialization fails, use the 2D presentation fallback. If AI compute initialization fails, fall back to CPU/cloud inference.

## Safety and user control

- Never overclock, undervolt, change fan curves, modify drivers or alter OS power plans automatically.
- Never disable thermal protections or platform battery protections.
- Do not silently download large local models. Show storage/RAM requirements and request user approval.
- The user can choose Battery saving, Balanced or Performance mode; automatic mode is the default and respects OS power/thermal signals.
- Hardware inventory stays local by default. Share only coarse capability information when needed for support and only with consent.
- Adaptation must not reduce diagnostic data integrity, ECU read/write verification, backup behavior or security checks.

## Platform implementation status

- Windows: CPU/RAM and AC/battery state are collected through Windows APIs. DXGI now enumerates non-software display adapters and reports the largest dedicated video-memory value exposed by an adapter. This is display-adapter discovery only; it does not validate CUDA, DirectML, ONNX Runtime, TensorRT or Vulkan compute. Generic thermal temperature and battery-saver state remain unavailable in this adapter.
- Android 8.0/API 26+: `AndroidHardwareCollector` collects CPU/RAM, battery/power and supported thermal state; component temperature reads are best-effort and remain unknown when sysfs is unavailable. The Kotlin `AndroidRuntimeProfileAdapter` maps this snapshot into a Kotlin-side shared-contract representation and selects the Android runtime profile. `MainActivity` starts/stops `AndroidRuntimeMonitor` with its lifecycle, applies the profile to `AndroidRuntimeWorkloadController`, and passes the applied profile to `EmbeddedLocalModelManager`. This is a Kotlin runtime path, not a JNI bridge into the portable C++ `HardwareSnapshot`/`select_runtime_profile()` implementation. Dedicated VRAM remains unknown and GPU compute remains false until a real inference backend is initialized.
- Shared C++20 layer: deterministic policy maps HardwareSnapshot to RuntimeProfile. Graphics adapter availability controls 3D presentation eligibility; validated GPU compute controls inference acceleration eligibility. `InferenceBackendRegistry` accepts explicit registrations only from a runtime adapter after a usable inference session has been created and self-tested. Library/driver discovery alone must never register GPU compute.
- Unreal/3D: the profile exposes a presentation mode and animation reduction, but full render-scale, LOD, shadow, effect and frame-rate management still requires renderer integration.
- AI inference: select among cloud, CPU and GPU backends only after verifying that the backend is actually installed and initialized. The presence of CUDA/Vulkan/DirectX hardware alone is not proof that a model can run.

## Optional ONNX Runtime DirectML adapter

The portable core contains an `OnnxRuntimeDirectMlAdapter` integration. It is deliberately disabled in default builds, so Linux, Android and Windows builds without the DirectML package retain the CPU/cloud fallback and do not claim GPU inference.

To enable it on Windows, install an ONNX Runtime distribution that includes the DirectML execution provider, its headers, `onnxruntime.lib` and `onnxruntime_providers_dml.lib`. Configure with:

```powershell
cmake -S . -B build -A x64 -DAUTOMINDAI_ENABLE_ONNXRUNTIME_DIRECTML=ON -DAUTOMINDAI_ONNXRUNTIME_ROOT="C:/path/to/onnxruntime"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The application supplies a model path and an explicit float-tensor smoke-test contract (input/output names, positive input dimensions and matching finite input values). Registration succeeds only after DirectML provider session creation and a real model run that returns a non-empty finite float tensor. Missing files, invalid contracts, provider errors, unsupported output types and runtime exceptions fail closed. The adapter retains the initialized session for its lifetime; callers must keep the adapter alive while it is registered.

This is an integration point, not a bundled model or a claim that every ONNX model/operator is supported by DirectML. The smoke-test model must contain an operator supported by the installed DirectML provider. GPU placement/performance and device selection still require validation on the target Windows PC and GPU driver. If the optional package is not installed or the adapter fails, the registry must not advertise GPU compute; the caller should retain the CPU/cloud path.

## Current implementation limits

The portable C++ policy, unit tests, Windows CPU/RAM/power collector and Windows DXGI adapter/VRAM discovery are implemented. The Qt presentation bridge now applies the policy's 2D/3D avatar mode rather than always forcing 3D; the QML 3D loader is gated by that selected mode. Unknown Windows power-source status remains explicitly unknown. A thread-safe registry now calls a runtime adapter's initialization/self-test method before registering backend metadata, and withdraws a previously registered backend if reinitialization fails. The registry does not itself load ONNX Runtime or DirectML; the adapter is a trusted integration boundary and must perform a real model-backed session test. The Android Kotlin collector, profile adapter, lifecycle monitor and workload controller are connected through `MainActivity`; the Kotlin policy remains separately implemented and is not yet backed by a JNI bridge to the C++ policy. Android device/emulator validation is still required. Target-device ONNX Runtime/DirectML provider validation with a known DirectML-compatible smoke model, generic Windows thermal monitoring, live GPU telemetry, actual renderer quality switching, inference scheduler integration and persistent Android sync remain incomplete. Device/emulator runtime validation is still required.

## Acceptance tests

- Unknown/incomplete hardware data selects a safe non-accelerated fallback.
- Low RAM or low CPU selects Minimal mode.
- A graphics-only adapter permits 3D presentation but does not enable AI GPU inference.
- A compute backend without graphics capability does not enable 3D presentation.
- A capable device can select High mode without consuming all available RAM.
- Battery saver and thermal pressure stop heavy background work and reduce animation.
- Graphics or GPU-compute initialization failure falls back without crashing diagnostics.
- Profile changes do not interrupt an active diagnostic operation or partially committed file.
- API-26 Android device runs core diagnostics/sync with the 2D fallback; newer GLES-capable devices can expose graphics eligibility.
- Windows integrated-GPU and discrete-GPU configurations are both tested.
