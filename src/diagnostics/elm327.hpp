#pragma once

#include "common/result.hpp"
#include "diagnostics/obd2.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace automind::diagnostics {

// One decoded ELM327 response line. Header is populated when AT H1 output
// includes an 11-bit or 29-bit CAN identifier. Data excludes an optional CAN DLC.
struct Elm327Frame {
    std::string header;
    std::vector<std::uint8_t> data;
};

// Parses textual ELM327 output with headers enabled or disabled. It accepts
// space-separated bytes and compact hexadecimal response lines. It does not
// reassemble ISO-TP multi-frame messages; those are rejected by higher layers.
common::Result<std::vector<Elm327Frame>> parse_elm327_response(
    std::string_view response);

// Extracts and decodes a positive Mode 01 response (41 <PID> <data...>).
// If several ECU frames answer, the first matching response is returned.
common::Result<LiveParameter> decode_elm327_mode01_response(
    std::uint8_t requested_pid, const std::vector<Elm327Frame>& frames);

// Extracts and decodes a positive Mode 01 supported-PID bitmap (41 <base> <4 bytes>).
common::Result<SupportedPidRange> decode_elm327_supported_pid_response(
    std::uint8_t range_base_pid, const std::vector<Elm327Frame>& frames);

// Extracts and decodes a positive Mode 03 response (43 <DTC bytes...>).
common::Result<std::vector<DiagnosticTroubleCode>> decode_elm327_dtc_response(
    const std::vector<Elm327Frame>& frames);

} // namespace automind::diagnostics
