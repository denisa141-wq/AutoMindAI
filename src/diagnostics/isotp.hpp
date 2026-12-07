#pragma once

#include "common/result.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace automind::diagnostics {

// Classic CAN frame used by the ISO-TP layer. CAN FD is intentionally not
// accepted by this first implementation.
struct CanFrame {
    std::uint32_t identifier{};
    bool extended_identifier{false};
    std::vector<std::uint8_t> data;
};

struct IsoTpSettings {
    std::chrono::milliseconds consecutive_frame_timeout{1000};
    std::size_t maximum_payload_size{4095};
};

// Stateful ISO 15765-2 classic-CAN receive-side reassembler.
// Feed frames in receive order. A value is returned only when a complete
// single-frame or multi-frame payload has been assembled.
class IsoTpReassembler {
public:
    explicit IsoTpReassembler(IsoTpSettings settings = {});

    common::Result<std::optional<std::vector<std::uint8_t>>> feed(
        const CanFrame& frame,
        std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());

    void reset() noexcept;
    [[nodiscard]] bool in_progress() const noexcept;

private:
    IsoTpSettings settings_;
    std::vector<std::uint8_t> payload_;
    std::size_t expected_size_{0};
    std::uint8_t next_sequence_{1};
    std::uint32_t active_identifier_{0};
    bool active_extended_identifier_{false};
    std::chrono::steady_clock::time_point deadline_{};
    bool active_{false};
};

} // namespace automind::diagnostics
