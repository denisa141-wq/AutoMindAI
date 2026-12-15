# OBD-II diagnostics foundation

AutoMindAI 0.28.0 includes the transport-independent OBD-II decoder, ELM327 response parser, serial command client, and supported-PID discovery. The 0.10.0 reference is historical and identifies the original milestone.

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

The ELM327 text parser does not open a COM/TTY device, configure an adapter, send requests, or reassemble ISO-TP multi-frame messages. ISO-TP is a separate classic-CAN receive-side component described below; neither component currently connects to physical CAN hardware.


## ISO-TP classic-CAN receive reassembly

The standalone `IsoTpReassembler` accepts classic CAN frames (up to 8 data bytes) and reassembles ISO-TP single-frame and first/consecutive-frame payloads. It validates 11-bit/29-bit CAN identifier ranges, payload bounds, consecutive-frame sequence numbers and inter-frame timeouts. A multi-frame message is bound to the CAN identifier and identifier format of its first frame so frames from different ECUs cannot be combined.

The component is receive-side only. It does not transmit flow-control frames, schedule outgoing diagnostic requests, interface with a CAN/J2534 adapter, or integrate with the ELM327 serial client. Automated tests use synthetic CAN frames; physical CAN hardware validation remains outstanding.

## ELM327 transport (0.10.0)

`IByteChannel` separates the command client from the operating-system transport. `SerialPortChannel` implements 8-N-1 serial I/O for Windows COM ports and POSIX tty devices. Typical Linux device names include `/dev/ttyUSB0`, `/dev/ttyACM0`, and `/dev/rfcomm0`; on Windows use `COM3` or a higher COM port name. Bluetooth Classic SPP works only after pairing the adapter and exposing it as a virtual serial port. BLE GATT is not implemented.

`Elm327Client::initialize()` resets and configures the adapter (`ATZ`, `ATE0`, `ATL0`, `ATS1`, `ATH1`, `ATSP0`, `ATAT1`). `read_pid()` issues Mode 01 requests and `read_dtcs()` issues Mode 03. Commands are serialized by a mutex. Reads stop at the ELM prompt (`>`), have a hard response-size limit, and use bounded retry/timeout settings. Adapter-level negative replies may be retried up to three times. Transport timeouts, partial writes, response overflow, and I/O failures mark the command stream desynchronized; subsequent commands are rejected until the client is reconstructed around a newly opened channel. This fail-closed behavior prevents a late response from being mistaken for the reply to a later command. The adapter's automatic protocol selection is requested; the software does not claim support for every vehicle protocol or every low-quality clone.

Example integration:

```cpp
auto port = SerialPortChannel::open("/dev/ttyUSB0", 38400);
if (!port) { /* report port.error().message */ }
auto shared_channel = std::shared_ptr<IByteChannel>(std::move(port.value()));
Elm327Client client(shared_channel);
auto initialized = client.initialize();
if (initialized) {
    auto rpm = client.read_pid(0x0C);
    auto dtcs = client.read_dtcs();
}
```

The serial device name and baud rate are platform/adapter dependent. Do not assume 38400 baud for all clones; select the rate specified by the adapter. The current milestone is verified with a fake byte channel only, not a physical vehicle.


## Supported Mode 01 PID discovery (introduced in 0.28.0)

The diagnostics layer decodes the four-byte supported-PID bitmap returned by Mode 01 requests (PID 00, 20, 40, 60, 80, A0, C0 and E0). The ELM327 client can walk the advertised ranges, stopping when the ECU does not advertise another range. Discovery is bounded to the eight standard ranges and reports malformed or missing responses as errors.

The current API reports PIDs advertised by the first responding ECU frame. It does not merge capabilities across multiple ECUs, infer unsupported manufacturer-specific PIDs, or guarantee that a PID will return live data on every request. PID support must still be checked per vehicle and ECU. The implementation is verified with deterministic fake-channel tests only; physical adapter and vehicle testing remains outstanding.
