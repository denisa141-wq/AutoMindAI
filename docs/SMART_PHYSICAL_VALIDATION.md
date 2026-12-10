# SMART and storage temperature physical validation

Status: software parsing and aggregation are implemented; **physical-device acceptance is pending**.

## Required test matrix

| Device path | Required coverage |
|---|---|
| SATA HDD | SMART overall health, temperature, power-on hours, reallocated/pending/uncorrectable sectors |
| SATA SSD | health/wear indicator, temperature, media/data integrity errors where exposed |
| NVMe SSD | critical warning, composite temperature, available spare, percentage used, media/data integrity errors |
| USB-to-SATA bridge | verify bridge pass-through; record unsupported devices as unavailable |
| USB-to-NVMe enclosure | verify NVMe pass-through and controller-specific temperature reporting |
| RAID / Storage Spaces | document controller visibility and per-physical-drive limitations |

## Test procedure

1. Record Windows version, controller/driver, device model, firmware, connection type, and whether the shell is elevated.
2. Run `tools/hardware/check-smart.ps1` and preserve its JSON output.
3. If smartmontools is installed, run `smartctl --scan-open`, then `smartctl -a -j` for every discovered device. Capture exit status and JSON output; smartctl exit bits must not be interpreted as a simple process failure.
4. Compare the report with the manufacturer's diagnostic utility and the drive's raw SMART/NVMe log.
5. Confirm that unavailable attributes remain unknown, not healthy; verify temperature units and wear-percent direction.
6. Repeat after reconnect/reboot and with a non-administrator account to document privilege-dependent visibility.

## Release gate

Do not display a green "drive healthy" verdict from a missing SMART reading. Keep separate values for device-reported health, temperature, wear, and read/write error counters. A physical acceptance report must list each tested model/firmware/connection and attach the raw reports. CI can validate parsing and mocked data only; it cannot certify physical hardware.
