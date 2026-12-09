# Hardware sensor collection

## Decision

Use LibreHardwareMonitorLib as the optional sensor provider. It is free/open
source under MPL-2.0; check and ship all applicable third-party notices for the
exact pinned package and dependency versions. Do not add a commercial SDK.

## Process boundary

The main AutoMindAI runtime is C++20. LibreHardwareMonitorLib is a .NET library,
so it is isolated in a small .NET worker instead of being linked directly into
the native core:

```text
Windows 10/11
  |-- native inventory collectors (planned: DXGI, SetupAPI, PDH/WMI)
  |-- AutoMindAI.HardwareSensorWorker (.NET 10 + LibreHardwareMonitorLib)
  |       |-- stdout: newline-delimited JSON snapshots
  |       '-- stderr: diagnostics only
  '-- AutoMindAI C++20 / Qt Core bridge
          |-- QProcess supervisor (direct process launch; no shell)
          |-- NDJSON validation, schema and timestamp checks
          '-- Hardware Upgrade Advisor (fed by validated semantic telemetry)
```

The worker is an isolated optional process. Failure to start it must not prevent
AutoMindAI from starting; native inventory and other features remain available.
No network port is opened. Do not elevate privileges automatically. If Windows
or a device denies sensor access, mark the data unavailable and continue.

## Data quality rules

- A reading is valid only when the sensor provides a finite numeric value.
- Sensor names and types are preserved; hardware-specific names must not be
  treated as a universal stable API.
- A missing reading is unknown, never zero.
- A stale snapshot is not used for bottleneck decisions.
- Instantaneous peaks do not trigger purchase recommendations. The advisor
  requires sustained workload pressure and independent evidence.
- The worker is read-only. It never changes firmware, drivers, power limits,
  clocks, fan curves, thermal protections, or hardware configuration.
- The C++ bridge rejects unknown schema versions, malformed sensor records,
  stale snapshots and timestamps too far in the future.
- The bridge launches the worker directly, never through a shell, and uses
  bounded exponential restart delay (1–30 seconds).

## Build and validation status

The worker source and build instructions are committed independently of the
native CMake build. The optional Qt Core bridge supervises the process and
validates each NDJSON snapshot. A Windows CI job must restore NuGet dependencies,
publish the worker for win-x64, compile the Qt bridge and run protocol tests
before the collector is considered production-ready. No physical hardware
sensor test is claimed by this source-only change.

## Semantic telemetry mapping

The C++ aggregator currently accepts only documented LibreHardwareMonitor
load-sensor identities:

- CPU: hardware type `Cpu`, sensor type `Load`, sensor name `CPU Total`.
- GPU: hardware type beginning with `Gpu`, sensor type `Load`, sensor name
  `GPU Core`.
- RAM: hardware type `Memory`, sensor type `Load`, sensor name `Memory`.
- VRAM: hardware type beginning with `Gpu`, sensor type `Load`, sensor name
  `GPU Memory`.

Unknown labels and missing values remain unavailable. For systems with multiple
matching devices, the highest valid load is retained so a busy device is not
hidden by an idle one. Storage busy percentage is intentionally not inferred
from capacity, throughput or SMART values.

Sustained pressure is evaluated over a rolling window of ten one-second samples.
At least eight valid samples for the same metric must be at or above 85 percent.
A gap longer than three seconds resets the window. Duplicate, out-of-order,
stale and malformed snapshots cannot build sustained pressure.

This mapping is a conservative first adapter. Physical hardware tests across
Intel, AMD and NVIDIA devices are still required before treating sensor
availability as universal.
