## Hardware-aware runtime foundation

The runtime is split into three stages:

1. **Inventory:** Windows APIs report logical CPU count, physical/available RAM, display-adapter presence and dedicated video memory.
2. **Monitoring:** a persistent platform monitor samples CPU utilization between calls, reports system-volume free/total capacity and power-source state. CPU utilization is intentionally unknown on the first sample; unsupported sensor values remain unknown.
3. **Adaptation:** a deterministic policy selects Minimal/Balanced/High profiles and limits background work when CPU load, free disk space, power or thermal state requires it. GPU display capability is not treated as proof of AI compute; GPU inference is enabled only after a backend adapter initializes and passes its self-test.

The current Windows collector does **not** claim SMART drive-health, CPU/GPU temperature, fan-speed or battery-saver telemetry. Those require separately validated providers and remain unknown rather than being guessed. The monitor is read-only: it does not change Windows power plans, drivers, BIOS settings or thermal limits.

