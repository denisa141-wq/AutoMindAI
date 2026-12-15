# OBD-II diagnostics foundation

AutoMindAI 0.8.1 includes a transport-independent decoder for selected standard OBD-II data.

## Included

- CLI utility: `automindai --decode-dtc 0301` prints `P0301`. Input must be exactly four hexadecimal characters representing the two raw DTC bytes.

- SAE J2012 / ISO 15031-6 two-byte DTC decoding into P/C/B/U families.
- DTC payload parsing with validation for incomplete pairs and `0xFFFF` no-data markers.
- Selected Mode 01 PID decoding: calculated load (04), coolant temperature (05), manifold pressure (0B), engine RPM (0C), vehicle speed (0D), timing advance (0E), intake air temperature (0F), and throttle position (11).
- Explicit errors for unsupported PIDs and incorrect payload lengths.

## Deliberate limitations

This is a decoding layer only. It does not open a vehicle connection, send CAN/ISO-TP/K-line requests, identify a vehicle, clear codes, run actuators, or write ECU memory. PID availability is vehicle-dependent and must be checked against the ECU's supported-PID response before requesting values. Manufacturer-specific diagnostics require separate, documented definitions and verified transport support.

All values are raw standard OBD-II conversions. They must not be treated as manufacturer-specific values or used alone for repair decisions.


## ELM327 text-response layer (0.9.0)

- Parses compact responses such as `410C1AF8` and spaced bytes such as `41 0C 1A F8`.
- Accepts CAN-header output with 11-bit or 29-bit identifiers, for example `7E8 04 41 0C 1A F8`; a DLC is removed only when it exactly matches the number of following bytes.
- Ignores `SEARCHING...` and prompt/echo noise where unambiguous; reports adapter responses such as `NO DATA`, `UNABLE TO CONNECT`, and `CAN ERROR` as errors.
- Extracts positive Mode 01 (`41 PID`) and Mode 03 (`43`) payloads and delegates value conversion to the existing OBD-II decoders.

The parser does not open a COM/TTY device, configure an adapter, send requests, or reassemble ISO-TP multi-frame messages. It is a protocol parsing layer only; physical communication is a separate milestone.
