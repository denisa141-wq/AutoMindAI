# Windows hardware inventory

## Current implementation

The Windows-native collector is read-only and uses operating-system APIs:

- CPU logical processor count: `GetActiveProcessorCount`.
- CPU model string: Windows processor registry inventory value.
- Physical RAM total and available: `GlobalMemoryStatusEx`.
- AC/battery and Battery Saver state: `GetSystemPowerStatus`.
- GPU adapter name, PCI vendor/device IDs and dedicated video memory:
  DXGI `IDXGIFactory1::EnumAdapters1` / `IDXGIAdapter1::GetDesc1`.

Software DXGI adapters are excluded from the hardware GPU list. Adapter records
are sorted by dedicated video memory, with the largest adapter used for the
existing runtime snapshot field.

## Deliberate unknowns

- DXGI inventory does not prove CUDA, DirectML, Vulkan or general compute support.
  `gpu_compute_available` therefore remains false until a dedicated compute
  backend probe is implemented.
- Thermal state remains Unknown; it is not guessed from CPU load or GPU name.
- GPU driver versions, storage models/health, motherboard, BIOS and connected
  device driver versions are not yet collected by this module.
- Missing/denied API data remains unknown rather than being represented as zero.

## Safety and permissions

The collector performs no writes to the registry, firmware, drivers, power
settings or device configuration. It does not request elevation and does not
install kernel drivers. It must not be used to automatically update or roll
back drivers.

At this stage the selected runtime tier is logged for diagnostics only. It
does not yet force Qt/Unreal rendering quality, change inference backends or
alter task concurrency. Those controls will be connected after inventory
validation on supported Windows hardware.

## Validation

The Windows CI test verifies CPU topology and physical-memory inventory, and
checks the invariant that DXGI inventory alone does not assert compute support.
Physical hardware coverage across Intel, AMD and NVIDIA adapters remains
necessary before claiming universal sensor or compute compatibility.
