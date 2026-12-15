#include "diagnostics/elm327_client.hpp"

#include "common/error.hpp"

#include <algorithm>
#include <cctype>
#include <thread>
#include <utility>

namespace automind::diagnostics {
namespace {

constexpr auto kMaximumTimeout = std::chrono::seconds(60);
constexpr auto kMaximumInterByteTimeout = std::chrono::seconds(1);
constexpr unsigned int kMaximumRetries = 3U;

common::Error io_error(std::string message) {
    return common::Error::make(common::ErrorCode::Io, std::move(message));
}

common::Error invalid_error(std::string message) {
    return common::Error::make(common::ErrorCode::InvalidArgument, std::move(message));
}

common::Error state_error(std::string message) {
    return common::Error::make(common::ErrorCode::InvalidState, std::move(message));
}

std::string trim(std::string value) {
    const auto first = std::find_if_not(value.begin(), value.end(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    });
    const auto last = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    }).base();
    if (first >= last) {
        return {};
    }
    value.assign(first, last);
    return value;
}

bool rejected(const std::string& response) {
    auto normalized = trim(response);
    std::transform(normalized.begin(), normalized.end(), normalized.begin(), [](unsigned char ch) {
        return static_cast<char>(std::toupper(ch));
    });
    return normalized == "?" ||
           normalized.find("NO DATA") != std::string::npos ||
           normalized.find("UNABLE TO CONNECT") != std::string::npos ||
           normalized.find("CAN ERROR") != std::string::npos ||
           normalized.find("BUS INIT: ERROR") != std::string::npos ||
           normalized.find("BUS INIT ERROR") != std::string::npos ||
           normalized.find("STOPPED") != std::string::npos ||
           normalized.find("BUFFER FULL") != std::string::npos;
}

} // namespace

Elm327Client::Elm327Client(std::shared_ptr<IByteChannel> channel, Elm327Settings settings)
    : channel_(std::move(channel)), settings_(settings) {
    if (settings_.command_timeout <= std::chrono::milliseconds::zero() ||
        settings_.command_timeout > kMaximumTimeout) {
        settings_.command_timeout = std::chrono::milliseconds(2000);
    }
    if (settings_.initialization_timeout <= std::chrono::milliseconds::zero() ||
        settings_.initialization_timeout > kMaximumTimeout) {
        settings_.initialization_timeout = std::chrono::milliseconds(5000);
    }
    if (settings_.inter_byte_timeout <= std::chrono::milliseconds::zero() ||
        settings_.inter_byte_timeout > kMaximumInterByteTimeout) {
        settings_.inter_byte_timeout = std::chrono::milliseconds(80);
    }
    settings_.retries = std::min(settings_.retries, kMaximumRetries);
}

bool Elm327Client::valid_command(const std::string& command) {
    return !command.empty() && command.size() <= 32U &&
           std::all_of(command.begin(), command.end(), [](unsigned char ch) {
               return (ch >= '0' && ch <= '9') ||
                      (ch >= 'A' && ch <= 'Z') ||
                      (ch >= 'a' && ch <= 'z');
           });
}

common::Result<std::string> Elm327Client::transact(
    const std::string& command, std::chrono::milliseconds timeout) {
    if (!channel_) {
        return common::Result<std::string>::failure(
            state_error("ELM327 channel is not connected"));
    }
    if (desynchronized_) {
        return common::Result<std::string>::failure(state_error(
            "ELM327 response state is unknown after a transport failure; reconnect the adapter"));
    }

    const std::string wire = command + '\r';
    const auto sent = channel_->write_all(wire);
    if (!sent) {
        // write_all may have sent a prefix before reporting an error. Do not
        // issue another command on a stream whose command boundary is unknown.
        desynchronized_ = true;
        return common::Result<std::string>::failure(sent.error());
    }

    const auto deadline = std::chrono::steady_clock::now() + timeout;
    std::string response;
    response.reserve(256U);
    char buffer[128]{};

    while (std::chrono::steady_clock::now() < deadline) {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now());
        const auto wait_time = std::min(
            settings_.inter_byte_timeout,
            std::max(remaining, std::chrono::milliseconds(1)));
        const auto received = channel_->read_some(buffer, wait_time);
        if (!received) {
            desynchronized_ = true;
            return common::Result<std::string>::failure(received.error());
        }

        for (std::size_t index = 0; index < received.value(); ++index) {
            if (buffer[index] == '>') {
                return common::Result<std::string>::success(trim(std::move(response)));
            }
            if (response.size() >= 8192U) {
                desynchronized_ = true;
                return common::Result<std::string>::failure(
                    io_error("ELM327 response exceeded 8192 bytes"));
            }
            response.push_back(buffer[index]);
        }
    }

    // A late prompt/response could otherwise be mistaken for the next command.
    desynchronized_ = true;
    return common::Result<std::string>::failure(
        io_error("Timeout waiting for ELM327 prompt after command " + command));
}

common::Result<std::string> Elm327Client::transact_with_retry(
    const std::string& command, std::chrono::milliseconds timeout) {
    common::Error last_error = io_error("ELM327 command failed");
    for (unsigned int attempt = 0; attempt <= settings_.retries; ++attempt) {
        const auto result = transact(command, timeout);
        if (!result) {
            // Transport errors are not retried: the stream may be desynchronized.
            return result;
        }
        if (!rejected(result.value())) {
            return result;
        }
        last_error = io_error("ELM327 rejected command " + command + ": " + result.value());
        if (attempt < settings_.retries) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
    return common::Result<std::string>::failure(std::move(last_error));
}

common::Result<std::string> Elm327Client::command(
    const std::string& command_text, std::chrono::milliseconds timeout) {
    if (!valid_command(command_text)) {
        return common::Result<std::string>::failure(invalid_error(
            "ELM327 commands must contain 1-32 ASCII letters or digits"));
    }
    if (timeout < std::chrono::milliseconds::zero() || timeout > kMaximumTimeout) {
        return common::Result<std::string>::failure(invalid_error(
            "ELM327 command timeout must be between 0 and 60000 milliseconds"));
    }

    std::lock_guard<std::mutex> lock(mutex_);
    const auto effective_timeout = timeout == std::chrono::milliseconds::zero()
        ? settings_.command_timeout
        : timeout;
    return transact_with_retry(command_text, effective_timeout);
}

common::Result<void> Elm327Client::initialize() {
    std::lock_guard<std::mutex> lock(mutex_);
    initialized_ = false;
    if (!channel_) {
        return common::Result<void>::failure(state_error("ELM327 channel is not connected"));
    }
    if (desynchronized_) {
        return common::Result<void>::failure(state_error(
            "Cannot initialize a desynchronized ELM327 channel; reconnect the adapter"));
    }

    const std::vector<std::string> commands{
        "ATZ", "ATE0", "ATL0", "ATS1", "ATH1", "ATSP0", "ATAT1"};
    for (const auto& command_text : commands) {
        const auto result = transact_with_retry(command_text, settings_.initialization_timeout);
        if (!result) {
            return common::Result<void>::failure(result.error());
        }
    }
    initialized_ = true;
    return common::Result<void>::success();
}

common::Result<LiveParameter> Elm327Client::read_pid(std::uint8_t pid) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_) {
        return common::Result<LiveParameter>::failure(
            state_error("ELM327 adapter is not initialized"));
    }

    constexpr char hex[] = "0123456789ABCDEF";
    const std::string command_text = std::string("01") +
        hex[(pid >> 4U) & 0x0FU] + hex[pid & 0x0FU];
    const auto response = transact_with_retry(command_text, settings_.command_timeout);
    if (!response) {
        return common::Result<LiveParameter>::failure(response.error());
    }

    const auto frames = parse_elm327_response(response.value());
    if (!frames) {
        return common::Result<LiveParameter>::failure(frames.error());
    }
    return decode_elm327_mode01_response(pid, frames.value());
}

common::Result<std::vector<std::uint8_t>> Elm327Client::read_supported_pids() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_) {
        return common::Result<std::vector<std::uint8_t>>::failure(
            state_error("ELM327 adapter is not initialized"));
    }

    std::vector<std::uint8_t> supported;
    std::uint8_t range_base = 0x00U;
    for (unsigned int range_count = 0; range_count < 8U; ++range_count) {
        constexpr char hex[] = "0123456789ABCDEF";
        const std::string command_text = std::string("01") +
            hex[(range_base >> 4U) & 0x0FU] + hex[range_base & 0x0FU];
        const auto response = transact_with_retry(command_text, settings_.command_timeout);
        if (!response) {
            return common::Result<std::vector<std::uint8_t>>::failure(response.error());
        }
        const auto frames = parse_elm327_response(response.value());
        if (!frames) {
            return common::Result<std::vector<std::uint8_t>>::failure(frames.error());
        }
        const auto decoded = decode_elm327_supported_pid_response(range_base, frames.value());
        if (!decoded) {
            return common::Result<std::vector<std::uint8_t>>::failure(decoded.error());
        }
        supported.insert(supported.end(),
                         decoded.value().supported_pids.begin(),
                         decoded.value().supported_pids.end());
        if (!decoded.value().next_range_available) {
            return common::Result<std::vector<std::uint8_t>>::success(std::move(supported));
        }
        range_base = static_cast<std::uint8_t>(range_base + 0x20U);
    }
    return common::Result<std::vector<std::uint8_t>>::failure(
        invalid_error("Supported-PID discovery exceeded the eight standard ranges"));
}

common::Result<std::vector<DiagnosticTroubleCode>> Elm327Client::read_dtcs() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_) {
        return common::Result<std::vector<DiagnosticTroubleCode>>::failure(
            state_error("ELM327 adapter is not initialized"));
    }

    const auto response = transact_with_retry("03", settings_.command_timeout);
    if (!response) {
        return common::Result<std::vector<DiagnosticTroubleCode>>::failure(response.error());
    }

    const auto frames = parse_elm327_response(response.value());
    if (!frames) {
        return common::Result<std::vector<DiagnosticTroubleCode>>::failure(frames.error());
    }
    return decode_elm327_dtc_response(frames.value());
}

void Elm327Client::close() noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    initialized_ = false;
    desynchronized_ = true;
    if (channel_) {
        channel_->close();
    }
}

} // namespace automind::diagnostics
