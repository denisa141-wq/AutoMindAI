#include "diagnostics/obd2.hpp"
#include "common/error.hpp"

#include <array>
#include <sstream>
#include <utility>

namespace automind::diagnostics {
namespace {
common::Error invalid(std::string message) {
    return common::Error::make(common::ErrorCode::InvalidArgument, std::move(message));
}

std::string dtc_string(char prefix, unsigned first, unsigned second,
                       unsigned third, unsigned fourth) {
    std::ostringstream out;
    out << prefix << first << std::hex << std::uppercase
        << second << third << fourth;
    return out.str();
}
}

common::Result<std::optional<DiagnosticTroubleCode>> decode_dtc(
    std::uint8_t first, std::uint8_t second) {
    if (first == 0x00 && second == 0x00)
        return common::Result<std::optional<DiagnosticTroubleCode>>::success(std::nullopt);
    if (first == 0xFF && second == 0xFF)
        return common::Result<std::optional<DiagnosticTroubleCode>>::failure(
            invalid("0xFFFF is an unavailable/no-data marker, not a DTC"));

    static constexpr std::array<char, 4> prefixes{'P', 'C', 'B', 'U'};
    static constexpr std::array<DtcSystem, 4> systems{
        DtcSystem::Powertrain, DtcSystem::Chassis,
        DtcSystem::Body, DtcSystem::Network};
    const auto category = static_cast<unsigned>((first >> 6U) & 0x03U);
    const auto first_digit = static_cast<unsigned>((first >> 4U) & 0x03U);
    const auto second_digit = static_cast<unsigned>(first & 0x0FU);
    const auto third_digit = static_cast<unsigned>((second >> 4U) & 0x0FU);
    const auto fourth_digit = static_cast<unsigned>(second & 0x0FU);

    DiagnosticTroubleCode dtc;
    dtc.system = systems[category];
    dtc.code = dtc_string(prefixes[category], first_digit, second_digit,
                          third_digit, fourth_digit);
    return common::Result<std::optional<DiagnosticTroubleCode>>::success(std::move(dtc));
}

common::Result<std::vector<DiagnosticTroubleCode>> decode_dtc_payload(
    const std::vector<std::uint8_t>& payload) {
    if ((payload.size() % 2U) != 0U)
        return common::Result<std::vector<DiagnosticTroubleCode>>::failure(
            invalid("OBD-II DTC payload must contain complete two-byte codes"));
    std::vector<DiagnosticTroubleCode> result;
    result.reserve(payload.size() / 2U);
    for (std::size_t i = 0; i < payload.size(); i += 2U) {
        if (payload[i] == 0xFF && payload[i + 1U] == 0xFF) continue;
        auto decoded = decode_dtc(payload[i], payload[i + 1U]);
        if (!decoded)
            return common::Result<std::vector<DiagnosticTroubleCode>>::failure(decoded.error());
        if (decoded.value()) result.push_back(*decoded.value());
    }
    return common::Result<std::vector<DiagnosticTroubleCode>>::success(std::move(result));
}

common::Result<SupportedPidRange> decode_mode01_supported_pid_range(
    std::uint8_t range_base_pid, const std::vector<std::uint8_t>& data) {
    if (range_base_pid > 0xE0U || (range_base_pid % 0x20U) != 0U) {
        return common::Result<SupportedPidRange>::failure(
            invalid("Supported-PID range base must be 0x00..0xE0 in 0x20 increments"));
    }
    if (data.size() != 4U) {
        return common::Result<SupportedPidRange>::failure(
            invalid("Supported-PID bitmap must contain exactly four bytes"));
    }

    SupportedPidRange range;
    range.first_pid = static_cast<std::uint8_t>(range_base_pid + 1U);
    for (unsigned int bit_index = 0; bit_index < 32U; ++bit_index) {
        // Bit 32 is the continuation flag, not a PID. In the final 0xE0
        // range it is reserved; converting 0x100 to uint8_t would wrap to 0.
        if (bit_index == 31U) continue;
        const unsigned int byte_index = bit_index / 8U;
        const unsigned int bit_in_byte = 7U - (bit_index % 8U);
        if ((data[byte_index] & (1U << bit_in_byte)) == 0U) continue;
        const auto pid = static_cast<std::uint8_t>(
            static_cast<unsigned int>(range_base_pid) + bit_index + 1U);
        range.supported_pids.push_back(pid);
    }
    // The least-significant bit advertises PID base+0x20, which is the
    // continuation marker for the next supported-PID bitmap.
    range.next_range_available = range_base_pid < 0xE0U &&
        (data[3] & 0x01U) != 0U;
    return common::Result<SupportedPidRange>::success(std::move(range));
}

common::Result<LiveParameter> decode_mode01_pid(
    std::uint8_t pid, const std::vector<std::uint8_t>& data) {
    std::size_t expected = 1U;
    switch (pid) {
    case 0x04: case 0x05: case 0x0B: case 0x0D:
    case 0x0E: case 0x0F: case 0x11:
        expected = 1U;
        break;
    case 0x0C:
        expected = 2U;
        break;
    default:
        return common::Result<LiveParameter>::failure(invalid(
            "Unsupported Mode 01 PID: 0x" + [&] { std::ostringstream s; s << std::hex
                << std::uppercase << static_cast<unsigned>(pid); return s.str(); }()));
    }

    if (data.size() != expected) {
        return common::Result<LiveParameter>::failure(invalid(
            "OBD-II PID data length mismatch: expected " + std::to_string(expected) + " byte(s)"));
    }

    double value = 0.0;
    std::string name;
    MeasurementUnit unit = MeasurementUnit::Percent;
    switch (pid) {
    case 0x04:
        name = "Calculated engine load";
        value = static_cast<double>(data[0]) * 100.0 / 255.0;
        unit = MeasurementUnit::Percent;
        break;
    case 0x05:
        name = "Engine coolant temperature";
        value = static_cast<double>(data[0]) - 40.0;
        unit = MeasurementUnit::Celsius;
        break;
    case 0x0B:
        name = "Intake manifold absolute pressure";
        value = static_cast<double>(data[0]);
        unit = MeasurementUnit::Kpa;
        break;
    case 0x0C:
        name = "Engine speed";
        value = static_cast<double>((static_cast<unsigned>(data[0]) * 256U) + data[1]) / 4.0;
        unit = MeasurementUnit::Rpm;
        break;
    case 0x0D:
        name = "Vehicle speed";
        value = static_cast<double>(data[0]);
        unit = MeasurementUnit::KmPerHour;
        break;
    case 0x0E:
        name = "Timing advance";
        value = static_cast<double>(data[0]) / 2.0 - 64.0;
        unit = MeasurementUnit::Degree;
        break;
    case 0x0F:
        name = "Intake air temperature";
        value = static_cast<double>(data[0]) - 40.0;
        unit = MeasurementUnit::Celsius;
        break;
    case 0x11:
        name = "Throttle position";
        value = static_cast<double>(data[0]) * 100.0 / 255.0;
        unit = MeasurementUnit::Percent;
        break;
    default:
        break; // PID was validated above.
    }
    return common::Result<LiveParameter>::success(
        LiveParameter{pid, std::move(name), value, unit});
}

} // namespace automind::diagnostics
