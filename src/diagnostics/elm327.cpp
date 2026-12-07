#include "diagnostics/elm327.hpp"
#include "common/error.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <utility>

namespace automind::diagnostics {
namespace {

common::Error parse_error(std::string message) {
    return common::Error::make(common::ErrorCode::Parse, std::move(message));
}

common::Error invalid_error(std::string message) {
    return common::Error::make(common::ErrorCode::InvalidArgument, std::move(message));
}

std::string trim(std::string value) {
    const auto first = std::find_if_not(value.begin(), value.end(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    });
    const auto last = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    }).base();
    if (first >= last) return {};
    value.assign(first, last);
    return value;
}

std::string upper(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::toupper(ch));
    });
    return value;
}

bool is_hex(std::string_view value) {
    return !value.empty() && std::all_of(value.begin(), value.end(), [](unsigned char ch) {
        return std::isxdigit(ch) != 0;
    });
}

bool valid_can_header(std::string_view token) {
    if ((token.size() != 3U && token.size() != 8U) || !is_hex(token)) return false;
    std::uint32_t identifier = 0U;
    for (const char ch : token) {
        identifier <<= 4U;
        if (ch >= '0' && ch <= '9') identifier |= static_cast<std::uint32_t>(ch - '0');
        else identifier |= static_cast<std::uint32_t>(ch - 'A' + 10);
    }
    return token.size() == 3U ? identifier <= 0x7FFU : identifier <= 0x1FFFFFFFU;
}

bool parse_byte(std::string_view token, std::uint8_t& value) {
    if (token.size() != 2U || !is_hex(token)) return false;
    unsigned parsed = 0;
    std::istringstream input{std::string(token)};
    input >> std::hex >> parsed;
    if (!input || parsed > 0xFFU) return false;
    value = static_cast<std::uint8_t>(parsed);
    return true;
}

common::Result<Elm327Frame> parse_line(std::string line) {
    line = upper(trim(std::move(line)));
    if (line.empty() || line == "OK")
        return common::Result<Elm327Frame>::success(Elm327Frame{});

    // Strip the ELM prompt if it was not separated onto its own line.
    line.erase(std::remove(line.begin(), line.end(), '>'), line.end());
    line = trim(std::move(line));
    if (line.empty() || line == "OK")
        return common::Result<Elm327Frame>::success(Elm327Frame{});

    if (line == "NO DATA" || line == "UNABLE TO CONNECT" ||
        line == "BUS INIT: ERROR" || line == "BUS INIT ERROR" ||
        line == "STOPPED" || line == "CAN ERROR" || line == "BUFFER FULL") {
        return common::Result<Elm327Frame>::failure(parse_error("ELM327 reported: " + line));
    }
    if (line == "?" || line.find("ERROR") != std::string::npos)
        return common::Result<Elm327Frame>::failure(parse_error("ELM327 command/response error: " + line));
    if (line.rfind("SEARCHING", 0) == 0 || line.rfind("BUS INIT", 0) == 0)
        return common::Result<Elm327Frame>::success(Elm327Frame{});

    // A one-byte command echo (for example "03") is not a response frame.
    if (line.find_first_of(" \t") == std::string::npos &&
        is_hex(line) && (line.size() % 2U) != 0U) {
        return common::Result<Elm327Frame>::success(Elm327Frame{});
    }

    std::vector<std::string> tokens;
    std::istringstream words(line);
    for (std::string token; words >> token;) tokens.push_back(std::move(token));
    if (tokens.empty()) return common::Result<Elm327Frame>::success(Elm327Frame{});

    Elm327Frame frame;
    std::size_t first_byte = 0;
    if ((tokens.front().size() == 3U || tokens.front().size() == 8U) &&
        is_hex(tokens.front()) && tokens.size() > 1U) {
        if (!valid_can_header(tokens.front()))
            return common::Result<Elm327Frame>::failure(
                parse_error("CAN response header is outside the 11-bit/29-bit identifier range"));
        frame.header = tokens.front();
        first_byte = 1U;
    }

    std::vector<std::uint8_t> bytes;
    if (tokens.size() == 1U && first_byte == 0U) {
        const auto& compact = tokens.front();
        if ((compact.size() % 2U) != 0U || !is_hex(compact))
            return common::Result<Elm327Frame>::failure(parse_error("Malformed hexadecimal ELM327 response"));
        for (std::size_t i = 0; i < compact.size(); i += 2U) {
            std::uint8_t byte{};
            if (!parse_byte(std::string_view(compact).substr(i, 2U), byte))
                return common::Result<Elm327Frame>::failure(parse_error("Malformed hexadecimal byte in ELM327 response"));
            bytes.push_back(byte);
        }
    } else {
        for (std::size_t i = first_byte; i < tokens.size(); ++i) {
            std::uint8_t byte{};
            if (!parse_byte(tokens[i], byte))
                return common::Result<Elm327Frame>::failure(parse_error("Malformed byte token in ELM327 response: " + tokens[i]));
            bytes.push_back(byte);
        }
    }

    // With CAN headers enabled ELM327 commonly prints: 7E8 04 41 0C 1A F8.
    // Remove the DLC only when it exactly matches the number of following bytes.
    if (!frame.header.empty() && bytes.size() >= 2U && bytes.front() <= 8U &&
        static_cast<std::size_t>(bytes.front()) == bytes.size() - 1U) {
        bytes.erase(bytes.begin());
    }
    if (bytes.empty())
        return common::Result<Elm327Frame>::success(Elm327Frame{});

    frame.data = std::move(bytes);
    return common::Result<Elm327Frame>::success(std::move(frame));
}

} // namespace

common::Result<std::vector<Elm327Frame>> parse_elm327_response(std::string_view response) {
    std::vector<Elm327Frame> frames;
    std::string line;
    std::istringstream input{std::string(response)};
    while (std::getline(input, line)) {
        auto parsed = parse_line(line);
        if (!parsed) return common::Result<std::vector<Elm327Frame>>::failure(parsed.error());
        if (!parsed.value().data.empty()) frames.push_back(std::move(parsed.value()));
    }
    if (frames.empty()) {
        const auto normalized = upper(trim(std::string(response)));
        if (normalized.empty() || normalized == "OK" || normalized == ">")
            return common::Result<std::vector<Elm327Frame>>::success({});
        if (normalized.rfind("SEARCHING", 0) == 0)
            return common::Result<std::vector<Elm327Frame>>::success({});
        return common::Result<std::vector<Elm327Frame>>::failure(
            parse_error("ELM327 response contains no diagnostic data"));
    }
    return common::Result<std::vector<Elm327Frame>>::success(std::move(frames));
}

common::Result<LiveParameter> decode_elm327_mode01_response(
    std::uint8_t requested_pid, const std::vector<Elm327Frame>& frames) {
    for (const auto& frame : frames) {
        if (frame.data.size() >= 2U && frame.data[0] == 0x41U &&
            frame.data[1] == requested_pid) {
            std::vector<std::uint8_t> payload(frame.data.begin() + 2, frame.data.end());
            return decode_mode01_pid(requested_pid, payload);
        }
    }
    return common::Result<LiveParameter>::failure(invalid_error(
        "No positive Mode 01 response for requested PID"));
}

common::Result<SupportedPidRange> decode_elm327_supported_pid_response(
    std::uint8_t range_base_pid, const std::vector<Elm327Frame>& frames) {
    for (const auto& frame : frames) {
        if (frame.data.size() >= 2U && frame.data[0] == 0x41U &&
            frame.data[1] == range_base_pid) {
            std::vector<std::uint8_t> payload(frame.data.begin() + 2, frame.data.end());
            return decode_mode01_supported_pid_range(range_base_pid, payload);
        }
    }
    return common::Result<SupportedPidRange>::failure(invalid_error(
        "No positive Mode 01 supported-PID response for requested range"));
}

common::Result<std::vector<DiagnosticTroubleCode>> decode_elm327_dtc_response(
    const std::vector<Elm327Frame>& frames) {
    for (const auto& frame : frames) {
        if (!frame.data.empty() && frame.data[0] == 0x43U) {
            std::vector<std::uint8_t> payload(frame.data.begin() + 1, frame.data.end());
            return decode_dtc_payload(payload);
        }
    }
    return common::Result<std::vector<DiagnosticTroubleCode>>::failure(invalid_error(
        "No positive Mode 03 response was received"));
}

} // namespace automind::diagnostics
