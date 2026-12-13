#include "diagnostics/isotp.hpp"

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

CanFrame frame(std::initializer_list<std::uint8_t> bytes) {
    return CanFrame{0x7E8U, false, std::vector<std::uint8_t>(bytes)};
}

void decodes_single_frame() {
    IsoTpReassembler rx;
    const auto result = rx.feed(frame({0x03, 0x41, 0x0C, 0x1A}));
    CHECK(result);
    CHECK(result.value().has_value());
    CHECK(result.value().value() == std::vector<std::uint8_t>({0x41, 0x0C, 0x1A}));
    CHECK(!rx.in_progress());
}

void reassembles_multi_frame() {
    IsoTpReassembler rx;
    const auto now = std::chrono::steady_clock::now();
    const auto first = rx.feed(frame({0x10, 0x0A, 1, 2, 3, 4, 5, 6}), now);
    CHECK(first);
    CHECK(!first.value().has_value());
    CHECK(rx.in_progress());
    const auto last = rx.feed(frame({0x21, 7, 8, 9, 10, 0xAA, 0xAA, 0xAA}), now + std::chrono::milliseconds(10));
    CHECK(last);
    CHECK(last.value().has_value());
    CHECK(last.value().value() == std::vector<std::uint8_t>({1,2,3,4,5,6,7,8,9,10}));
    CHECK(!rx.in_progress());
}

void rejects_bad_sequence_and_resets() {
    IsoTpReassembler rx;
    const auto now = std::chrono::steady_clock::now();
    CHECK(rx.feed(frame({0x10, 0x09, 1, 2, 3, 4, 5, 6}), now));
    const auto bad = rx.feed(frame({0x22, 7, 8}), now + std::chrono::milliseconds(1));
    CHECK(!bad);
    CHECK(!rx.in_progress());
}

void expires_incomplete_message() {
    IsoTpReassembler rx({std::chrono::milliseconds(20), 4095});
    const auto now = std::chrono::steady_clock::now();
    CHECK(rx.feed(frame({0x10, 0x09, 1, 2, 3, 4, 5, 6}), now));
    const auto expired = rx.feed(frame({0x21, 7, 8}), now + std::chrono::milliseconds(21));
    CHECK(!expired);
    CHECK(!rx.in_progress());
}

void rejects_interleaved_can_identifiers_and_resets() {
    IsoTpReassembler rx;
    const auto now = std::chrono::steady_clock::now();
    auto first = frame({0x10, 0x09, 1, 2, 3, 4, 5, 6});
    CHECK(rx.feed(first, now));
    CHECK(rx.in_progress());

    auto other_id = frame({0x21, 7, 8});
    other_id.identifier = 0x7E9U;
    const auto mixed = rx.feed(other_id, now + std::chrono::milliseconds(1));
    CHECK(!mixed);
    CHECK(!rx.in_progress());

    CHECK(rx.feed(first, now + std::chrono::milliseconds(2)));
    auto other_format = frame({0x21, 7, 8});
    other_format.extended_identifier = true;
    const auto mixed_format = rx.feed(other_format, now + std::chrono::milliseconds(3));
    CHECK(!mixed_format);
    CHECK(!rx.in_progress());
}

void rejects_empty_consecutive_frame_and_resets() {
    IsoTpReassembler rx;
    const auto now = std::chrono::steady_clock::now();
    CHECK(rx.feed(frame({0x10, 0x09, 1, 2, 3, 4, 5, 6}), now));
    CHECK(rx.in_progress());
    const auto malformed = rx.feed(frame({0x21}), now + std::chrono::milliseconds(1));
    CHECK(!malformed);
    CHECK(!rx.in_progress());
}

void expires_at_exact_deadline() {
    IsoTpReassembler rx({std::chrono::milliseconds(20), 4095});
    const auto now = std::chrono::steady_clock::now();
    CHECK(rx.feed(frame({0x10, 0x09, 1, 2, 3, 4, 5, 6}), now));
    const auto expired = rx.feed(frame({0x21, 7, 8}), now + std::chrono::milliseconds(20));
    CHECK(!expired);
    CHECK(!rx.in_progress());
}

void validates_can_identifier_and_flow_status() {
    IsoTpReassembler rx;
    CanFrame invalid_standard{0x800U, false, {0x01, 0xAA}};
    CHECK(!rx.feed(invalid_standard));
    CanFrame invalid_extended{0x20000000U, true, {0x01, 0xAA}};
    CHECK(!rx.feed(invalid_extended));
    CHECK(!rx.feed(frame({0x33, 0x00, 0x00})));
    CHECK(rx.feed(frame({0x30, 0x00, 0x00})));
}

void rejects_malformed_frames() {
    IsoTpReassembler rx;
    CHECK(!rx.feed(frame({0x08, 1, 2, 3, 4, 5, 6, 7})));
    CHECK(!rx.feed(frame({0x10, 0x06, 1, 2, 3, 4, 5, 6})));
    CHECK(!rx.feed(frame({0x30, 0x00})));
    CHECK(!rx.feed(frame({})));
    CHECK(!rx.feed(frame({0x00, 1, 2})));
}
}

int main() {
    decodes_single_frame();
    reassembles_multi_frame();
    rejects_bad_sequence_and_resets();
    expires_incomplete_message();
    rejects_malformed_frames();
    validates_can_identifier_and_flow_status();
    rejects_interleaved_can_identifiers_and_resets();
    rejects_empty_consecutive_frame_and_resets();
    expires_at_exact_deadline();
    if (failures != 0) {
        std::cerr << failures << " ISO-TP tests failed\n";
        return 1;
    }
    std::cout << "All ISO-TP tests passed\n";
    return 0;
}
