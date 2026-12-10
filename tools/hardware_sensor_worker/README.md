# AutoMindAI Hardware Sensor Worker

A small Windows-side telemetry process. It uses the free/open-source
LibreHardwareMonitor library and writes one JSON snapshot per line to stdout.
It does not change clocks, fan curves, voltages, power limits, drivers, firmware,
or Windows settings.

## Build

Requirements: Windows 10/11 x64 and the .NET 10 SDK.

```powershell
dotnet restore .\tools\hardware_sensor_worker\HardwareSensorWorker.csproj
dotnet publish .\tools\hardware_sensor_worker\HardwareSensorWorker.csproj -c Release -r win-x64 --self-contained true
```

The self-contained publish includes the .NET runtime. NuGet restore downloads
LibreHardwareMonitorLib and its transitive dependencies; the application must
retain the corresponding third-party notices and license texts in any packaged
distribution.

## Run

```powershell
.\tools\hardware_sensor_worker\bin\Release\net10.0\win-x64\publish\AutoMindAI.HardwareSensorWorker.exe --interval-ms 1000
```

The worker emits newline-delimited JSON (NDJSON). Each line is a complete
snapshot with schemaVersion, timestampUtc, status, sensors, and errors.
The default interval is 1000 ms and accepted values are clamped to 250–60000 ms.

## Transport contract

The native AutoMindAI process should launch this worker without shell expansion,
read stdout asynchronously, parse one JSON object per line, and treat stderr as
diagnostic text. It should restart the worker with bounded backoff if it exits.
The worker does not open a network listener or expose telemetry outside the
local machine. The C++ consumer must reject unknown schema versions and stale
snapshots; missing sensor readings must remain unknown rather than being
treated as zero.

Sensor values are raw library readings. Do not assume every device exposes every
sensor, and do not infer VRAM usage from total VRAM capacity. Access to some
low-level sensors may require elevated privileges; the worker deliberately does
not request administrator rights. When a sensor is unavailable, the rest of the
snapshot continues where possible and status becomes "degraded".

## Supported scope

LibreHardwareMonitor documents sensor support for motherboards, Intel/AMD CPUs,
NVIDIA/AMD/Intel GPUs, HDD/SSD/NVMe storage, and network cards. Actual sensor
availability depends on device firmware, drivers, and hardware support.

## Licensing

LibreHardwareMonitor is MPL-2.0. Its repository also identifies separately
licensed third-party components. Keep the upstream license and all applicable
third-party notices with redistributions. AutoMindAI does not relicense or
modify the upstream library.
