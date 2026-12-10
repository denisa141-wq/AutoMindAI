#include "diagnostics/elm327.hpp"

#include <iostream>
#include <vector>

using namespace automind::diagnostics;

namespace {
int failures = 0;
void check(bool value, const char* expression, int line) {
    if (!value) {
        ++failures;
        std::cerr << "FAIL line " << line << ": " << expression << '\n';
    }
}
#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, __LINE__)

void decodes_standard_dtc() {
    const auto decoded = decode_dtc(0x03, 0x01);
    CHECK(decoded);
    CHECK(decoded.value().has_value());
    CHECK(decoded.value()->code == "P0301");
    CHECK(decoded.value()->system == DtcSystem::Powertrain);
}

void handles_empty_and_unavailable_dtc_values() {
    const auto empty = decode_dtc(0x00, 0x00);
    CHECK(empty);
    CHECK(!empty.value().has_value());
    const auto unavailable = decode_dtc(0xFF, 0xFF);
    CHECK(!unavailable);
    const auto payload = decode_dtc_payload({0x03, 0x01, 0xFF, 0xFF});
    CHECK(payload);
    CHECK(payload.value().size() == 1U);
    CHECK(payload.value()[0].code == "P0301");
    CHECK(!decode_dtc_payload({0x03}));
}

void decodes_mode01_pid_values() {
    const auto rpm = decode_mode01_pid(0x0C, {0x1A, 0xF8});
    CHECK(rpm);
    CHECK(rpm.value().value == 1726.0);
    CHECK(rpm.value().unit == MeasurementUnit::Rpm);
    const auto coolant = decode_mode01_pid(0x05, {0x5A});
    CHECK(coolant);
    CHECK(coolant.value().value == 50.0);
    CHECK(coolant.value().unit == MeasurementUnit::Celsius);
    CHECK(!decode_mode01_pid(0x0C, {0x1A}));
    CHECK(!decode_mode01_pid(0x99, {0x00}));
}

void decodes_supported_pid_bitmap_without_continuation_marker() {
    const auto range = decode_mode01_supported_pid_range(
        0x00, {0x80, 0x00, 0x00, 0x01});
    CHECK(range);
    CHECK(range.value().supported_pids == std::vector<std::uint8_t>({0x01}));
    CHECK(range.value().next_range_available);
}

void does_not_wrap_final_supported_pid_marker_to_pid_zero() {
    const auto range = decode_mode01_supported_pid_range(
        0xE0, {0x00, 0x00, 0x00, 0x01});
    CHECK(range);
    CHECK(range.value().supported_pids.empty());
    CHECK(!range.value().next_range_available);

    const auto final_real_pid = decode_mode01_supported_pid_range(
        0xE0, {0x00, 0x00, 0x00, 0x02});
    CHECK(final_real_pid);
    CHECK(final_real_pid.value().supported_pids ==
          std::vector<std::uint8_t>({0xFF}));
}

void parses_compact_and_headered_elm_responses() {
    const auto compact = parse_elm327_response("410C1AF8\r>");
    CHECK(compact);
    CHECK(compact.value().size() == 1U);
    CHECK(compact.value()[0].data == std::vector<std::uint8_t>({0x41, 0x0C, 0x1A, 0xF8}));
    const auto headered = parse_elm327_response("7E8 04 41 0C 1A F8\r>");
    CHECK(headered);
    CHECK(headered.value().size() == 1U);
    CHECK(headered.value()[0].header == "7E8");
    CHECK(headered.value()[0].data == std::vector<std::uint8_t>({0x41, 0x0C, 0x1A, 0xF8}));
}

void rejects_out_of_range_can_headers() {
    CHECK(!parse_elm327_response("FFF 03 41 0C 00"));
    CHECK(!parse_elm327_response("20000000 03 41 0C 00"));
    CHECK(parse_elm327_response("7E8 03 41 0C 00"));
    CHECK(parse_elm327_response("18DAF110 03 41 0C 00"));
}

void decodes_positive_elm_responses() {
    const auto frames = parse_elm327_response("7E8 04 41 0C 1A F8");
    CHECK(frames);
    const auto rpm = decode_elm327_mode01_response(0x0C, frames.value());
    CHECK(rpm);
    CHECK(rpm.value().value == 1726.0);
    const auto dtcs = parse_elm327_response("43 03 01 FF FF");
    CHECK(dtcs);
    const auto decoded = decode_elm327_dtc_response(dtcs.value());
    CHECK(decoded);
    CHECK(decoded.value().size() == 1U);
    CHECK(decoded.value()[0].code == "P0301");
}

void reports_adapter_errors() {
    CHECK(!parse_elm327_response("NO DATA"));
    CHECK(!parse_elm327_response("CAN ERROR"));
    CHECK(!parse_elm327_response("41 0C GG"));
}
}

int main() {
    decodes_standard_dtc();
    handles_empty_and_unavailable_dtc_values();
    decodes_mode01_pid_values();
    decodes_supported_pid_bitmap_without_continuation_marker();
    does_not_wrap_final_supported_pid_marker_to_pid_zero();
    parses_compact_and_headered_elm_responses();
    rejects_out_of_range_can_headers();
    decodes_positive_elm_responses();
    reports_adapter_errors();
    if (failures != 0) {
        std::cerr << failures << " diagnostic protocol tests failed\n";
        return 1;
    }
    std::cout << "All diagnostic protocol tests passed\n";
    return 0;
}
