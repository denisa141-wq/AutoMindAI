# Changelog

## Unreleased — repository maintenance
- Added a Russian Windows/MSVC build guide based on the current CMake/Qt configuration.
- Added a repository cleanup helper that runs in dry-run mode by default, preserves the root verification note, refuses dirty working trees, and requires explicit `--apply` before staging historical removals.
- Updated the source manifest from the actual current repository tree; historical archives and legacy snapshots remain excluded from the canonical source list.
- No production ECU write/programming capability is claimed by this maintenance update.

## 0.4.0
- Added declared module dependencies.
- Added deterministic dependency resolution before module startup.
- Added clear errors for missing dependencies and dependency cycles.
- Preserved reverse-order shutdown and rollback using actual initialization order.
- Applied compiler warning flags to the application, core library, and tests.
- Added architecture and build documentation.

## 0.3.0
- Integrated INI configuration into application startup.
- Added a persistent application lifecycle and graceful stop request.
- Hardened module registration and initialization rollback.
- Replaced side-effecting assertions in tests with always-active checks.


## 0.5.0
- Added cross-platform dynamic library loading for native plugins.
- Added versioned C ABI v1 for plugin factories and lifecycle callbacks.
- Added optional startup plugin discovery via configuration (disabled by default).
- Added CLI commands for help, version, and config validation.
- Added a test plugin and loader integration tests.

## 0.6.0
- Added validated assistant profile settings for avatar, voice, language and communication style.
- Added CLI profile inspection and tests for customized and invalid settings.
- Established a stable settings contract for the future first-run graphical assistant setup.

## 0.6.1
- Centralized configuration value validation; `--check-config` and normal startup now reject invalid `modules.autoload` values consistently.
- Default configuration is resolved beside the executable. Relative plugin directories are resolved relative to the selected configuration file.
- Clarified that native plugins execute in-process and are not sandboxed; process-isolated extensions remain a future security milestone.

## 0.6.1
- Centralized `modules.autoload` validation for both config checks and application startup.
- Resolve the default configuration beside the actual executable on Windows, macOS, and Linux.
- Resolve relative plugin directories against the selected configuration file.
- Removed redundant startup-failure shutdown; module registry rollback remains the single owner of initialized-module cleanup.
- Added noexcept plugin-instance cleanup so exceptions from plugin `destroy()` cannot escape error cleanup or destructors.
- Added regression coverage for invalid autoload values.

## 0.7.0

- Added an optional Qt 6 Quick desktop application target.
- Added a first-launch assistant setup page and editable assistant profile page.
- Added atomic persistence of assistant profile values into the selected key/value configuration file.
- Added a single navigation shell and clearly marked placeholders for future automotive modules.
- Avatar previews are illustrative placeholders; actual 3D rendering, speech engines, and lip synchronization are not part of this milestone.
- Qt was unavailable in the build environment; GUI compilation/runtime verification remains pending.

## 0.8.0

- Added transport-independent standard OBD-II DTC decoding (P/C/B/U families).
- Added validated decoding for selected Mode 01 live-data PIDs.
- Added tests for DTC families, empty/no-data markers, malformed payloads, PID formulas, unsupported PIDs, and incorrect payload lengths.
- No vehicle transport, ECU write, code clearing, or manufacturer-specific diagnostics are included yet.

## 0.8.1

- Reject an explicitly empty `--decode-dtc` argument instead of starting the application loop.
- Treat `0xFFFF` words as padding when decoding a multi-DTC payload; direct single-code decoding still reports the marker as non-DTC.
- Validate `AssistantProfile` during normal application initialization, not only in the CLI validation path.
- Strengthen CLI regression tests with exact expected error text and a valid invalid-autoload fixture.
- Repair Qt Quick inline component placement, voice selection, card/avatar sizing, QML resource aliasing, and AUTOMOC setup.
- Copy the default configuration into the executable's runtime `config` directory for multi-configuration Visual Studio builds.
- Add GitHub Actions Qt 6.8.3 builds and tests for Ubuntu and Windows.

## 0.9.0

- Added ELM327 textual response parsing for compact and spaced hexadecimal output.
- Added optional 11-bit/29-bit CAN header parsing and conservative DLC removal.
- Added explicit handling for common ELM327 status/error responses.
- Added Mode 01 and Mode 03 positive-response extraction, reusing existing OBD-II decoders.
- Added regression tests for header/no-header responses, malformed bytes, adapter errors, RPM and DTC decoding.
- Physical serial/Bluetooth/Wi-Fi transport, adapter initialization, and ISO-TP multi-frame reassembly remain out of scope.

## 0.10.0
- Added a portable byte-channel interface and native serial-port implementation for Windows COM ports and POSIX tty devices.
- Added ELM327 reset/configuration sequence, command/prompt handling, bounded retries, timeouts, Mode 01 PID reads, and Mode 03 DTC reads.
- Added fake-channel regression tests so command sequencing and decoding can be tested without a physical adapter.
- Bluetooth Classic SPP is supported when paired as a virtual serial port; BLE GATT and Wi-Fi are not included.
