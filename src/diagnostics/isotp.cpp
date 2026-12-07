#include "diagnostics/isotp.hpp"
#include "common/error.hpp"

#include <algorithm>
#include <utility>

namespace automind::diagnostics {
namespace {
common::Error protocol_error(std::string message) {
    return common::Error::make(common::ErrorCode::Parse, std::move(message));
}
common::Error state_error(std::string message) {
    return common::Error::make(common::ErrorCode::InvalidState, std::move(message));
}
}

IsoTpReassembler::IsoTpReassembler(IsoTpSettings settings)
    : settings_(settings) {
    if (settings_.maximum_payload_size == 0U || settings_.maximum_payload_size > 4095U)
        settings_.maximum_payload_size = 4095U;
    if (settings_.consecutive_frame_timeout <= std::chrono::milliseconds::zero())
        settings_.consecutive_frame_timeout = std::chrono::milliseconds(1000);
}

common::Result<std::optional<std::vector<std::uint8_t>>> IsoTpReassembler::feed(
    const CanFrame& frame, std::chrono::steady_clock::time_point now) {
    if (active_ && now >= deadline_) {
        reset();
        return common::Result<std::optional<std::vector<std::uint8_t>>>::failure(
            state_error("ISO-TP consecutive-frame timeout"));
    }
    if ((!frame.extended_identifier && frame.identifier > 0x7FFU) ||
        (frame.extended_identifier && frame.identifier > 0x1FFFFFFFU))
        return common::Result<std::optional<std::vector<std::uint8_t>>>::failure(
            protocol_error("CAN identifier is outside the selected 11-bit/29-bit range"));
    if (frame.data.empty() || frame.data.size() > 8U)
        return common::Result<std::optional<std::vector<std::uint8_t>>>::failure(
            protocol_error("Classic CAN ISO-TP frame must contain 1 to 8 bytes"));

    const auto type = static_cast<std::uint8_t>(frame.data[0] >> 4U);
    if (type == 0U) {
        const auto length = static_cast<std::size_t>(frame.data[0] & 0x0FU);
        if (length == 0U || length > 7U || length > frame.data.size() - 1U)
            return common::Result<std::optional<std::vector<std::uint8_t>>>::failure(
                protocol_error("Invalid ISO-TP single-frame payload length"));
        reset();
        std::vector<std::uint8_t> result(frame.data.begin() + 1,
                                         frame.data.begin() + 1 + static_cast<std::ptrdiff_t>(length));
        return common::Result<std::optional<std::vector<std::uint8_t>>>::success(
            std::optional<std::vector<std::uint8_t>>(std::move(result)));
    }

    if (type == 1U) {
        if (frame.data.size() < 3U)
            return common::Result<std::optional<std::vector<std::uint8_t>>>::failure(
                protocol_error("ISO-TP first frame is too short"));
        const auto length = (static_cast<std::size_t>(frame.data[0] & 0x0FU) << 8U) |
                            static_cast<std::size_t>(frame.data[1]);
        if (length <= 7U || length > settings_.maximum_payload_size)
            return common::Result<std::optional<std::vector<std::uint8_t>>>::failure(
                protocol_error("ISO-TP first-frame payload length is outside configured limits"));
        payload_.assign(frame.data.begin() + 2, frame.data.end());
        active_identifier_ = frame.identifier;
        active_extended_identifier_ = frame.extended_identifier;
        if (payload_.size() > length) payload_.resize(length);
        expected_size_ = length;
        next_sequence_ = 1U;
        deadline_ = now + settings_.consecutive_frame_timeout;
        active_ = payload_.size() < expected_size_;
        if (!active_) {
            auto result = std::move(payload_);
            reset();
            return common::Result<std::optional<std::vector<std::uint8_t>>>::success(
                std::optional<std::vector<std::uint8_t>>(std::move(result)));
        }
        return common::Result<std::optional<std::vector<std::uint8_t>>>::success(std::nullopt);
    }

    if (type == 2U) {
        if (frame.data.size() < 2U) {
            reset();
            return common::Result<std::optional<std::vector<std::uint8_t>>>::failure(
                protocol_error("ISO-TP consecutive frame must contain at least one payload byte"));
        }
        if (!active_)
            return common::Result<std::optional<std::vector<std::uint8_t>>>::failure(
                state_error("ISO-TP consecutive frame received without an active first frame"));
        if (frame.identifier != active_identifier_ ||
            frame.extended_identifier != active_extended_identifier_) {
            reset();
            return common::Result<std::optional<std::vector<std::uint8_t>>>::failure(
                protocol_error("ISO-TP consecutive frame CAN identifier does not match the first frame"));
        }
        const auto sequence = static_cast<std::uint8_t>(frame.data[0] & 0x0FU);
        if (sequence != next_sequence_) {
            reset();
            return common::Result<std::optional<std::vector<std::uint8_t>>>::failure(
                protocol_error("ISO-TP consecutive-frame sequence mismatch"));
        }
        const auto remaining = expected_size_ - payload_.size();
        const auto count = std::min(remaining, frame.data.size() - 1U);
        payload_.insert(payload_.end(), frame.data.begin() + 1,
                        frame.data.begin() + 1 + static_cast<std::ptrdiff_t>(count));
        next_sequence_ = static_cast<std::uint8_t>((next_sequence_ + 1U) & 0x0FU);
        deadline_ = now + settings_.consecutive_frame_timeout;
        if (payload_.size() < expected_size_)
            return common::Result<std::optional<std::vector<std::uint8_t>>>::success(std::nullopt);
        auto result = std::move(payload_);
        reset();
        return common::Result<std::optional<std::vector<std::uint8_t>>>::success(
            std::optional<std::vector<std::uint8_t>>(std::move(result)));
    }

    if (type == 3U) {
        if (frame.data.size() < 3U)
            return common::Result<std::optional<std::vector<std::uint8_t>>>::failure(
                protocol_error("ISO-TP flow-control frame is too short"));
        const auto flow_status = static_cast<std::uint8_t>(frame.data[0] & 0x0FU);
        if (flow_status > 2U)
            return common::Result<std::optional<std::vector<std::uint8_t>>>::failure(
                protocol_error("ISO-TP flow-control frame contains a reserved flow status"));
        // Flow-control frames are transport control, not diagnostic payload.
        // This class is receive-only and does not schedule outgoing frames.
        return common::Result<std::optional<std::vector<std::uint8_t>>>::success(std::nullopt);
    }

    return common::Result<std::optional<std::vector<std::uint8_t>>>::failure(
        protocol_error("Reserved ISO-TP protocol-control information type"));
}

void IsoTpReassembler::reset() noexcept {
    payload_.clear();
    expected_size_ = 0U;
    next_sequence_ = 1U;
    active_identifier_ = 0U;
    active_extended_identifier_ = false;
    deadline_ = {};
    active_ = false;
}

bool IsoTpReassembler::in_progress() const noexcept { return active_; }

} // namespace automind::diagnostics
