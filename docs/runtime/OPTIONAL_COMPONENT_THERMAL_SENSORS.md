# Optional component thermal sensors

## Compatibility contract

GPU and storage temperature sensors are optional capabilities, never installation or startup requirements.

- A platform adapter reports a temperature only when it can read a recognized sensor and identify its component with reasonable confidence.
- Missing, permission-denied, unsupported, malformed, or implausible readings are represented as unavailable (`null`).
- Do not substitute CPU, battery, SoC, or generic device temperature for GPU or storage temperature.
- Device-wide thermal status remains an independent fallback signal and must continue to work when component sensors are absent.
- Sensor discovery must be bounded in time and resource use. Poll only while the runtime monitor is active; coalesce refresh requests.
- Adding support for another vendor, kernel driver, operating system, or sensor API must be implemented as a platform adapter. Do not make the common runtime depend on one vendor's sysfs layout.

## Current Android adapter

The Android adapter performs best-effort reads from Linux thermal zones and hwmon. It recognizes GPU labels such as `gpu`, `kgsl`, `gpuss`, and `graphics`, and storage labels such as `ufs`, `emmc`, `mmc`, `nvme`, `storage`, and `flash`.

Android vendors can hide these nodes or deny application access. Some devices expose no independent UFS/eMMC temperature sensor. In those cases the value remains null; the app must not request root access or fail startup.

The monitor samples component sensors every 10 seconds while active. Device-wide Android thermal status is collected separately.

## Runtime response policy

Initial conservative policy thresholds (not hardware shutdown specifications):

| Component | Warm | Hot | Critical |
|---|---:|---:|---:|
| GPU | 70 C | 80 C | 90 C |
| Storage | 55 C | 65 C | 75 C |

Warm pressure disables heavy background work and reduces animation rate. Hot/critical pressure additionally limits parallel work, prefers cloud inference, and disables the heavy 3D avatar path until temperatures recover. The highest known thermal severity wins. Unknown component temperatures do not create synthetic thermal pressure.

Thresholds must be configurable or replaceable by validated device-specific policy when reliable vendor guidance becomes available. Hysteresis/cooldown should be added before enabling rapid profile oscillation in production.

## Extension points

Future adapters may use supported OS APIs, vendor thermal frameworks, hwmon/sysfs, SMART/NVMe health interfaces, or platform-specific telemetry libraries. Examples include Windows sensor providers and Linux hwmon/thermal providers. Every adapter must preserve the same nullable capability contract and pass parser, permission-denial, missing-sensor, malformed-value, lifecycle, and thermal-policy tests.

## Validation boundary

Unit tests can validate parsing and policy without physical sensors. Actual sensor availability, accuracy, sampling cost, and thermal response must be verified on each target device family. A missing sensor is a supported state, not a failed installation.
