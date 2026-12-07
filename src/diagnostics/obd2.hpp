#pragma once

#include "common/result.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace automind::diagnostics {

enum class DtcSystem { Powertrain, Chassis, Body, Network };

struct DiagnosticTroubleCode {
    DtcSystem system{DtcSystem::Powertrain};
    std::string code;
};

// Decodes the two-byte SAE J2012 / ISO 15031-6 DTC representation.
// 0x0000 is the OBD-II "no DTC" padding value and returns an empty optional.
common::Result<std::optional<DiagnosticTroubleCode>> decode_dtc(
    std::uint8_t first, std::uint8_t second);

// Decodes a byte sequence containing consecutive two-byte DTC values.
// The caller must pass only the DTC data bytes, not the service/PID header.
common::Result<std::vector<DiagnosticTroubleCode>> decode_dtc_payload(
    const std::vector<std::uint8_t>& payload);

enum class MeasurementUnit { Percent, Rpm, KmPerHour, Celsius, Kpa, Degree };

struct LiveParameter {
    std::uint16_t pid{};
    std::string name;
    double value{};
    MeasurementUnit unit{MeasurementUnit::Percent};
};

struct SupportedPidRange {
    std::uint8_t first_pid{};
    std::vector<std::uint8_t> supported_pids;
    bool next_range_available{false};
};

// Decodes the four-byte Mode 01 supported-PID bitmap for a 0x20-aligned
// range base (0x00, 0x20, ... 0xE0). The bit order follows SAE J1979.
common::Result<SupportedPidRange> decode_mode01_supported_pid_range(
    std::uint8_t range_base_pid, const std::vector<std::uint8_t>& data);

// Decodes selected standard OBD-II Mode 01 PIDs. Unsupported PIDs and
// incorrect payload lengths return a structured error; no guessed values.
common::Result<LiveParameter> decode_mode01_pid(
    std::uint8_t pid, const std::vector<std::uint8_t>& data);

} // namespace automind::diagnostics
