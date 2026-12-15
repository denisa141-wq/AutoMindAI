# Hardware monitoring and telemetry

## Implemented pipeline

1. Inventory: Windows APIs report CPU identity, logical cores, RAM, display adapters, dedicated video memory, storage device model/capacity and Plug-and-Play metadata.
2. Live sensors: the optional .NET 10 LibreHardwareMonitor worker enumerates CPU, GPU, memory, motherboard, controller, storage and power-monitor sensors. It emits timestamped NDJSON snapshots; the Qt host validates schema, freshness, numeric values and line size, and restarts a failed worker with bounded backoff.
3. Aggregation: the C++ telemetry aggregator consumes CPU/GPU/RAM/VRAM load, CPU/GPU/storage temperatures, storage activity and explicitly named vendor-reported storage health values. Unknown readings remain unavailable; health is never inferred from capacity or model.
4. Adaptation: the resource advisor uses sustained load telemetry to recommend resource profiles. Temperature and storage health are exposed as telemetry for safety/UI decisions; they are not yet used to automatically throttle clocks, fans, voltage or power settings.

## SMART and sensor interpretation

LibreHardwareMonitor can expose SMART-derived storage sensors on supported controllers and drives. Availability varies by firmware, driver, bridge and privilege level. AutoMindAI only accepts explicit Storage Level readings named Remaining Life, Health, or Percentage Used (the latter is inverted to remaining life). It reports the weakest available drive reading. It does not claim that every SSD/HDD exposes SMART, does not synthesize a universal pass/fail verdict, and leaves health unknown if no recognized sensor is available.

Temperature readings are raw hardware-sensor values in Celsius. The aggregator reports the highest valid reading per CPU, GPU and storage family in each snapshot. Storage activity is accepted only from Storage Load sensors named Total Activity, Activity, or Disk Activity. These values are telemetry, not manufacturer-specific thermal or drive-health diagnoses.

## Operational limits

- Sensor collection requires the optional .NET 10 worker and compatible LibreHardwareMonitor sensor support.
- Some motherboard/CPU/GPU/storage sensors require elevated access or vendor drivers. The worker deliberately does not request administrator rights.
- The worker runs only while the desktop host is open.
- Windows inventory and live sensor collection are read-only. AutoMindAI does not change drivers, BIOS, fan curves, clocks, voltage, power limits or firmware.
- Physical SMART validation across SATA, NVMe, USB bridges and RAID controllers remains required before presenting a drive as healthy or unhealthy.
